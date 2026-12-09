"""Read-only final stock225 audit after the owned NVENC consumer gates."""
import argparse
import importlib.util
import json
import shlex
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument('--receipt', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--task', choices=('MIM-NVENC-002','MIM-NVENC-003'), default='MIM-NVENC-002')
p.add_argument('--web-sha256', default='')
p.add_argument('--web-version', default='')
p.add_argument('--expected-runtime-site', choices=('true','false'))
a = p.parse_args()
assert not a.output.exists(), 'Never overwrite a previous observation'
root = Path(__file__).resolve().parents[3]
web = root.parent / 'opensagetv-vibe-WebClient-Plugin'
if not web.is_dir():
    web = Path('/workspace/web-client-plugin')
spec = importlib.util.spec_from_file_location('commission', web / 'scripts/commission-mobile.py')
C = importlib.util.module_from_spec(spec)
spec.loader.exec_module(C)
cfg = C.configuration('ubuntu_gpu')
receipt = json.loads(a.receipt.read_text())
r = {'task': a.task, 'passed': False, 'readOnly': True}
try:
    r['activity'] = C.activity(cfg)
    assert r['activity']['safeToRestart'], 'Final audit requires independently idle test server'
    r['installed'] = C.request(cfg, '/v1/control', {'action': 'plugin.inspect',
        'plugin_id': 'SageTVFFmpegPluginLinux', 'refresh': 'true'}, mcp=True)
    assert r['installed']['installedVersion'] == receipt['version']
    if a.expected_runtime_site is not None:
        r['runtimeSite'] = C.request(cfg, '/v1/control', {'action':'plugin.config_get',
            'plugin_id':'SageTVFFmpegPluginLinux','setting':'stdinctrl.runtime_bitrate_control'},mcp=True)['value']
        assert r['runtimeSite'] == a.expected_runtime_site
    if a.web_version:
        r['webInstalled'] = C.request(cfg, '/v1/control', {'action':'plugin.inspect',
            'plugin_id':'sagetvwebplayer','refresh':'true'}, mcp=True)
        assert r['webInstalled']['installedVersion'] == a.web_version
    with C.ssh(cfg) as ssh:
        prefix = 'docker exec ' + shlex.quote(cfg['unraid_container_name']) + ' '
        runtime = '/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
        r['stockFilesVerified'] = C.remote(ssh, prefix + 'sh -c "cd /opt/sagetv/server && '
            'sha256sum -c /usr/local/share/sagetv-stock/protected.sha256"').count(': OK')
        assert r['stockFilesVerified'] == 20
        r['enginesAndIni'] = C.remote(ssh, prefix + 'sha256sum ' + runtime + 'ffmpeg.real ' +
            runtime + 'ffprobe ' + runtime + 'ffmpeg.real.ini ' + runtime + 'ffmpeg.real.ini.default')
        assert r['enginesAndIni'] == receipt['unchangedBefore']
        r['installedHashes'] = C.remote(ssh, prefix + 'sha256sum ' + runtime +
            'ffmpeg_MIM /opt/sagetv/server/JARs/SageTVFFmpegPlugin.jar')
        hashes = r['installedHashes'].splitlines()
        assert hashes[0].split()[0] == receipt['wrapperSha256']
        assert hashes[1].split()[0] == receipt['jarSha256']
        if a.web_sha256:
            r['webWar'] = C.remote(ssh, prefix + 'sha256sum /opt/sagetv/server/jetty/webapps/SageTVWebPlayer.war').strip()
            assert r['webWar'].split()[0] == a.web_sha256
        r['runtime'] = json.loads(C.remote(ssh, prefix + runtime + 'ffmpeg_MIM --mim-status'))
        assert not r['runtime'].get('activeJobs'), 'Owned encoder did not retire'
        processes = C.remote(ssh, prefix + 'ps -eo pid,comm').splitlines()
        r['encoderProcesses'] = [line.strip() for line in processes if line.split() and
            line.split()[-1] in ('ffmpeg', 'ffmpeg.real', 'ffmpeg-mim', 'SageTVTranscoder')]
        assert not r['encoderProcesses']
        r['containerState'] = json.loads(C.remote(ssh, 'docker inspect --format ' +
            shlex.quote('{{json .State}}') + ' ' + shlex.quote(cfg['unraid_container_name'])))
        assert r['containerState']['Running']
        assert r['containerState'].get('Health', {}).get('Status') == 'healthy'
    r['webSockets'] = C.request(cfg, '/SageTVWebPlayer/socket/capabilities')
    assert r['webSockets']['activeSockets'] == r['webSockets']['activeWriters'] == 0
    r['passed'] = True
except Exception as exc:
    r['failure'] = type(exc).__name__ + ': ' + str(exc)[:1500]
finally:
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_text(json.dumps(r, indent=2) + '\n')
    print(json.dumps({'passed': r['passed'], 'failure': r.get('failure'), 'output': str(a.output)}))
raise SystemExit(0 if r['passed'] else 1)
