/* Reaches the always-on device from another network.
 *
 * Nothing that passes here is believed: inside goes HTTPS, with its own certificate and
 * credential. Functions may be called from any thread. */
#ifndef MANDUA_REACH_H_
#define MANDUA_REACH_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Size of the secret that a device is found by. */
#define MANDUA_REACH_SECRET 32
/* Size of its public half as text, with the zero at the end. */
#define MANDUA_REACH_ID 65

typedef struct mandua_reach mandua_reach;

/* Writes the public half of `secret`. */
void mandua_reach_id(const uint8_t* secret, char* id);

/* Lets others reach `address`, a host and a port of this computer. `relays` are addresses, one in each line.
 * Returns NULL and the reason if it cannot. Being online takes longer. */
mandua_reach* mandua_reach_serve(const uint8_t* secret, const char* relays,
                                 const char* address, char* error, size_t error_size);

/* Opens a port of this computer that leads to the device with that `id`. It connects when the
 * port is used, and again if the connection is lost. Returns NULL and the reason if it cannot. */
mandua_reach* mandua_reach_open(const char* id, const char* relays, uint16_t* port, char* error,
                                size_t error_size);

/* How it is connected: 0 not at all, 1 to a relay or through it, 2 directly to the other. */
int mandua_reach_state(const mandua_reach* reach);

/* Ends it, with all that goes through. Takes a second at most. */
void mandua_reach_close(mandua_reach* reach);

#ifdef __cplusplus
}
#endif

#endif /* MANDUA_REACH_H_ */
