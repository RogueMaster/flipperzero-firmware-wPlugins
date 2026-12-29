#include "bitchat_plugins.h"

#include <flipper_application/flipper_application.h>

static const BitchatCryptoApi k_bitchat_crypto_api = {
    .size = sizeof(BitchatCryptoApi),
    .sha256 = bc_sha256,
    .x25519_public_key = bc_x25519_public_key,
    .ed25519_public_key = bc_ed25519_public_key,
    .ed25519_sign = bc_ed25519_sign,
    .ed25519_verify = bc_ed25519_verify,
    .noise_cipher_encrypt = bc_noise_cipher_encrypt,
    .noise_cipher_decrypt = bc_noise_cipher_decrypt,
    .noise_hs_init = bc_noise_hs_init,
    .noise_hs_write_msg = bc_noise_hs_write_msg,
    .noise_hs_read_msg = bc_noise_hs_read_msg,
    .noise_hs_split = bc_noise_hs_split,
};

static const FlipperAppPluginDescriptor k_bitchat_crypto_descriptor = {
    .appid = BITCHAT_CRYPTO_PLUGIN_ID,
    .ep_api_version = BITCHAT_CRYPTO_PLUGIN_API,
    .entry_point = &k_bitchat_crypto_api,
};

const FlipperAppPluginDescriptor* bitchat_crypto_plugin_ep(void) {
    return &k_bitchat_crypto_descriptor;
}
