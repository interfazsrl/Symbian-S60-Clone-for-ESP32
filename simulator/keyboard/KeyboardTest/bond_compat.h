#pragma once

#include <stdint.h>

// ESP-IDF v5.5 bta_api.h / bta_dm_api.c. These entry points copy the address
// into a BTA message and dispatch it on the Bluetooth stack's task. Do not call
// BTM_SecBond directly from our worker or open an OBEX session to force a bond.
extern "C" {
void BTA_DmBondByTransport(uint8_t* address, uint8_t transport);
void BTA_DmBondCancel(uint8_t* address);
}
