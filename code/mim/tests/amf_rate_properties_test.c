#include <assert.h>
#include <stdio.h>
#include "../../compat/sagetv_amf_rateadapt.h"
typedef struct Driver {
    int64_t target, peak;
    int sequence[4], calls, fail_call, ignore, fail_read;
} Driver;
static int get(void *opaque, int peak, int64_t *value) {
    Driver *d = opaque;
    if (d->fail_read) return -1;
    *value = peak ? d->peak : d->target;
    return 0;
}
static int set(void *opaque, int peak, int64_t value) {
    Driver *d = opaque;
    d->sequence[d->calls++] = peak;
    if (d->calls == d->fail_call) return -1;
    if (d->ignore) return 0;
    if (peak) d->peak = value; else d->target = value;
    assert(d->target <= d->peak);
    return 0;
}
int main(void) {
    Driver down = { .target=6000000, .peak=6000000 };
    assert(!sagetv_amf_rate_update(&down,get,set,2000000,2000000));
    assert(down.sequence[0]==0 && down.sequence[1]==1);
    down.calls=0;
    assert(!sagetv_amf_rate_update(&down,get,set,6000000,6000000));
    assert(down.sequence[0]==1 && down.sequence[1]==0);
    for (int fail=1; fail<=2; ++fail) {
        Driver d={.target=6000000,.peak=6000000,.fail_call=fail};
        assert(sagetv_amf_rate_update(&d,get,set,2000000,2000000)<0);
        assert(d.calls==fail); /* No uncertain command replay. */
    }
    Driver ignored={.target=6000000,.peak=6000000,.ignore=1};
    assert(sagetv_amf_rate_update(&ignored,get,set,2000000,2000000)<0);
    Driver unreadable={.target=6000000,.peak=6000000,.fail_read=1};
    assert(sagetv_amf_rate_update(&unreadable,get,set,2000000,2000000)<0);
    assert(!unreadable.calls);
    assert(sagetv_amf_rate_update(&down,get,set,0,6000000)<0);
    assert(sagetv_amf_rate_update(&down,get,set,6000000,2000000)<0);
    assert(sagetv_amf_rate_update(0,get,set,2000000,2000000)<0);
    puts("PASS AMF high/low/recovery ordering, partial/ignored/read failures and bounds");
}
