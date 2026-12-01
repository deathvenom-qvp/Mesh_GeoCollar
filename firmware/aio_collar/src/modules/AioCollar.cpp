// Starts the AIO collar's own parts of the firmware. See AioCollar.h for how Meshtastic finds this.

#include "configuration.h"

#include "AioCollar.h"

#if defined(AIO_COLLAR)
#include "CollarLed.h"
#include "CollarModule.h"

void setupAioCollar()
{
    collarLed = new CollarLed(); // first, so the power-on flash shows as early as possible
    collarModule = new CollarModule();
}

#else

void setupAioCollar() {} // other boards: nothing to start

#endif
