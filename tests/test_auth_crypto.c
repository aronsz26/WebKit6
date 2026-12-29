#include "websix_auth_crypto.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    static const unsigned char message[] = "{\"state\":\"nonce\",\"cookies\":\"SID=test\"}";
    unsigned char secret[32], public_key[32], other_secret[32], other_public[32];
    unsigned char wire[sizeof message + WEBSIX_AUTH_OVERHEAD];
    unsigned char decoded[sizeof wire + 2], plain[sizeof message];
    char encoded[4 * ((sizeof wire + 2) / 3) + 1];

    assert(websix_auth_keypair(secret, public_key));
    assert(websix_auth_keypair(other_secret, other_public));
    assert(!websix_auth_seal(public_key, message, sizeof message, wire, sizeof wire - 1));
    assert(websix_auth_seal(public_key, message, sizeof message, wire, sizeof wire));
    size_t text = websix_auth_wire_encode(wire, sizeof wire, encoded, sizeof encoded);
    assert(text && !strchr(encoded, '+') && !strchr(encoded, '/'));
    assert(websix_auth_wire_decode(encoded, text, decoded, sizeof decoded) == sizeof wire);
    assert(!websix_auth_open(other_secret, other_public, decoded, sizeof wire, plain, sizeof plain));
    assert(websix_auth_open(secret, public_key, decoded, sizeof wire, plain, sizeof plain));
    assert(memcmp(plain, message, sizeof message) == 0);

    const size_t tampered[] = {0, 32, 44, sizeof wire - 1};
    for (size_t i = 0; i < sizeof tampered / sizeof tampered[0]; ++i) {
        decoded[tampered[i]] ^= 1;
        assert(!websix_auth_open(secret, public_key, decoded, sizeof wire, plain, sizeof plain));
        decoded[tampered[i]] ^= 1;
    }
    encoded[1] = '=';
    assert(!websix_auth_wire_decode(encoded, text, decoded, sizeof decoded));
    puts("sealed login: round trip, wrong key, truncation and tampering passed");
    return 0;
}
