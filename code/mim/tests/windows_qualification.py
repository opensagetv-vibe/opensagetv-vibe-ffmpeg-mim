"""Explicit idle Windows226 qualification; no Core/INI or service writes.

Uploads only a checked-in experiment to unique ProgramData scratch. Keeps
failure evidence and never replays an uncertain process launch.
"""
import argparse, base64, hashlib, json, time
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, build_opener, ProxyHandler
import paramiko

ROOT = Path(__file__).resolve().parents[3]
WORKSPACE = ROOT.parent.parent


def configuration():
    path = ROOT.parent.parent / 'projects/sagetvopen-sagetv-server-java11-gpu/config/windows226.local.json'
    cfg = json.loads(path.read_text())
    assert cfg['host'] == '192.168.10.226' and cfg['stock'] is True
    return cfg


def activity(cfg):
    request = Request('http://192.168.10.226:8270/v1/control',
                      data=urlencode({'action': 'server.activity'}).encode(),
                      headers={'Authorization': 'Bearer ' + cfg['core_mcp_token']})
    with build_opener(ProxyHandler({})).open(request, timeout=15) as response:
        return json.load(response)


def connect(cfg):
    connection = paramiko.Transport((cfg['host'], 22))
    connection.start_client(timeout=12)
    actual = base64.b64encode(hashlib.sha256(connection.get_remote_server_key().asbytes()).digest()).decode().rstrip('=')
    if actual != cfg['host_key_sha256']:
        connection.close()
        raise ValueError('Enrolled Windows SSH identity changed')
    connection.auth_password(cfg['username'], cfg['password'])
    return connection


def powershell(connection, script, timeout=210):
    body = "$ErrorActionPreference='Stop'\n$ProgressPreference='SilentlyContinue'\n" + script
    command = 'powershell.exe -NoProfile -NonInteractive -EncodedCommand ' + base64.b64encode(body.encode('utf-16le')).decode()
    channel = connection.open_session(timeout=12)
    channel.exec_command(command)
    deadline = time.monotonic() + timeout
    out, err = bytearray(), bytearray()
    try:
        while True:
            if channel.recv_ready(): out.extend(channel.recv(65536))
            if channel.recv_stderr_ready(): err.extend(channel.recv_stderr(65536))
            if channel.exit_status_ready() and not channel.recv_ready() and not channel.recv_stderr_ready(): break
            if time.monotonic() > deadline:
                raise TimeoutError('Inspect remote ownership before another launch')
            time.sleep(.05)
        return channel.recv_exit_status(), out.decode('utf-8-sig'), err.decode('utf-8-sig')
    finally:
        channel.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-windows226', action='store_true', required=True)
    parser.add_argument('--case', choices=('hevc', 'growing', 'growing-startup'), required=True)
    parser.add_argument('--wrapper', type=Path, help='Explicit candidate for the external growing experiment only')
    args = parser.parse_args()
    cfg = configuration()
    before = activity(cfg)
    assert before.get('safeToRestart') is True, 'Preserve foreign recordings/clients'
    stamp = time.strftime('%Y%m%dT%H%M%SZ', time.gmtime())
    output = (ROOT.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-WIN-003')
    output.mkdir(parents=True, exist_ok=True)
    target = output / (stamp + '-' + args.case + '.json')
    assert not target.exists()
    script = Path(__file__).with_name('windows_nvenc_rate.ps1')
    scratch = 'C:/ProgramData/OpenSageTVVibe/commissioning/MIM-WIN-003-' + stamp + '-' + args.case
    remote = scratch + '.ps1'
    result = {'task': 'MIM-WIN-003', 'host': cfg['host'], 'case': args.case,
              'before': before, 'remoteScratch': scratch, 'passed': False,
              'scriptSha256': hashlib.sha256(script.read_bytes()).hexdigest()}
    connection = connect(cfg)
    try:
        with paramiko.SFTPClient.from_transport(connection) as sftp:
            with sftp.open(remote, 'wx') as stream: stream.write(script.read_bytes())
            wrapper = 'C:/Program Files/SageTV/SageTV/plugins/SageTVFFmpegPlugin/runtime/ffmpeg_MIM.exe'
            if args.wrapper:
                assert args.case.startswith('growing') and args.wrapper.resolve().is_relative_to(ROOT.resolve())
                wrapper = scratch + '-candidate.exe'
                with sftp.open(wrapper, 'wx') as stream: stream.write(args.wrapper.read_bytes())
                result['candidateSha256'] = hashlib.sha256(args.wrapper.read_bytes()).hexdigest()
        options = '-VideoEncoder hevc_nvenc' if args.case == 'hevc' else "-Growing -Wrapper '" + wrapper + "'"
        if args.case == 'growing-startup': options += ' -StartupPolicy'
        code, out, err = powershell(connection,
            "& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File '" + remote +
            "' -OutputDirectory '" + scratch + "' " + options + "; exit $LASTEXITCODE")
        result.update(exit=code, stderr=err, experiment=json.loads(out))
        result['passed'] = code == 0 and result['experiment']['passed'] is True
    except Exception as error:
        result['error'] = str(error)
    finally:
        connection.close()
        result['after'] = activity(cfg)
        target.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({'passed': result['passed'], 'report': str(target), 'error': result.get('error')}), flush=True)
    return 0 if result['passed'] else 1


if __name__ == '__main__': raise SystemExit(main())
