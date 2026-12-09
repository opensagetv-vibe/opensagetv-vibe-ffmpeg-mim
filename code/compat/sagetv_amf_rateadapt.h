/* Optional SageTV encoder-thread AMF rate propagation. No driver linkage here:
 * callbacks use the already-owned AMF component and are independently tested.
 * A property receipt is NOT encoded-output bitrate qualification. */
#ifndef SAGETV_AMF_RATEADAPT_H
#define SAGETV_AMF_RATEADAPT_H
#include <stdint.h>

typedef int (*SageTVAmfRateGet)(void *opaque, int peak, int64_t *value);
typedef int (*SageTVAmfRateSet)(void *opaque, int peak, int64_t value);

static int sagetv_amf_rate_update(void *opaque, SageTVAmfRateGet get,
                                SageTVAmfRateSet set, int64_t target,
                                int64_t maximum)
{
    int64_t old_target, old_peak, actual_target, actual_peak;
    int peak_first;
    if (!opaque || !get || !set || target < 1000 || maximum < target)
        return -1;
    if (get(opaque, 0, &old_target) || get(opaque, 1, &old_peak))
        return -1;
    peak_first = target > old_target;
    /* Never temporarily submit target > peak to the component. On any failed
     * or ignored write the caller must stop, not retry or acknowledge success. */
    if (set(opaque, peak_first, peak_first ? maximum : target) ||
        set(opaque, !peak_first, peak_first ? target : maximum) ||
        get(opaque, 0, &actual_target) || get(opaque, 1, &actual_peak) ||
        actual_target != target || actual_peak != maximum)
        return -1;
    return 0;
}
#endif
