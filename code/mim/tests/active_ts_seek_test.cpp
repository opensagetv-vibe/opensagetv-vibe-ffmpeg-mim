#include "../active_ts_seek.h"
#include <cassert>
#include <iostream>
int main() {
    using namespace active_ts_seek;
    const std::string packets="pts_time=118.2|pos=1880000|flags=K_\n"
        "pts_time=119.7|pos=2068000|flags=K_\n"
        "pts_time=120.1|pos=2256000|flags=K_\nstart_time=0.032\n";
    auto p=plan(packets,120,4000000);assert(p&&p->key_pts==119.7);
    assert(p->offset==2068000-188*512);
    auto t=preroll(*p,120,"start_time=119.456\n");
    assert(t&&std::abs(*t-.576)<.000001);
    assert(!plan(packets,0,4000000));assert(!plan(packets,120,1));
    assert(!plan("pts_time=119|pos=188|flags=K_\n",120,4000000));
    assert(!plan("pts_time=119|pos=189|flags=K_\nstart_time=0\n",120,4000000));
    assert(!plan("pts_time=nan|pos=188|flags=K_\nstart_time=0\n",120,4000000));
    assert(!plan("pts_time=119|pos=188|flags=__\nstart_time=0\n",120,4000000));
    assert(!preroll(*p,120,"start_time=121\n"));
    assert(!preroll(*p,120,"start_time=0\n"));
    assert(!number("inf"));assert(!number("120oops"));
    assert(number(" 120.032\r").value()==120.032);
    std::cout<<"PASS active TS packet/offset/start/preroll positive and refusal guards\n";
}
