/* Core 2: casts all 64 screen columns on request.  Link with mulscale.s,
 * your core2 crt0 and timmy65_core2.cfg; load it at $8200 like main2.c. */
#ifdef __CC65__
#pragma static-locals(on)
#endif
#include "duo_shared.h"

int main(void)
{
    static uint8_t seq;

    MB->ack = MB->req;
    MB->ready = DUO_READY;
    for (;;) {
        seq = MB->req;
        if (seq != MB->ack) {
            cast_columns(0, 1);
            MB->ack = seq;
        }
    }
}
