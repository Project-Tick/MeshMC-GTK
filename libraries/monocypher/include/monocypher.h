// Monocypher version 4.0.3
//
// This file is dual-licensed.  Choose whichever licence you want from
// the two licences listed below.
//
// The first licence is a regular 2-clause BSD licence.  The second licence
// is the CC-0 from Creative Commons. It is intended to release Monocypher
// to the public domain.  The BSD licence serves as a fallback option.
//
// SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0
//
// ------------------------------------------------------------------------
//
// Copyright (c) 2017-2019, Loup Vaillant
// All rights reserved.
//
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the
//    distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// ------------------------------------------------------------------------
//
// Written in 2017-2019 by Loup Vaillant
//
// To the extent possible under law, the author(s) have dedicated all copyright
// and related neighboring rights to this software to the public domain
// worldwide.  This software is distributed without any warranty.
//
// You should have received a copy of the CC0 Public Domain Dedication along
// with this software.  If not, see
// <https://creativecommons.org/publicdomain/zero/1.0/>

#ifndef MONOCYPHER_H
#define MONOCYPHER_H

#include <stddef.h>
#include <stdint.h>

#ifdef MONOCYPHER_CPP_NAMESPACE
namespace MONOCYPHER_CPP_NAMESPACE
{
#elif defined(__cplusplus)
extern "C"
{
#endif

// Constant time comparisons
// -------------------------

// Return 0 if a and b are equal, -1 otherwise
gint crypto_verify16 (const guint8 a[16], const guint8 b[16]);
gint crypto_verify32 (const guint8 a[32], const guint8 b[32]);
gint crypto_verify64 (const guint8 a[64], const guint8 b[64]);

// Erase sensitive data
// --------------------
void crypto_wipe (void *secret, gsize size);

// Authenticated encryption
// ------------------------
void crypto_aead_lock (guint8 *cipher_text,
                       guint8 mac[16],
                       const guint8 key[32],
                       const guint8 nonce[24],
                       const guint8 *ad,
                       gsize ad_size,
                       const guint8 *plain_text,
                       gsize text_size);
gint crypto_aead_unlock (guint8 *plain_text,
                         const guint8 mac[16],
                         const guint8 key[32],
                         const guint8 nonce[24],
                         const guint8 *ad,
                         gsize ad_size,
                         const guint8 *cipher_text,
                         gsize text_size);

// Authenticated stream
// --------------------
typedef struct
{
  guint64 counter;
  guint8 key[32];
  guint8 nonce[8];
} crypto_aead_ctx;

void crypto_aead_init_x (crypto_aead_ctx *ctx,
                         const guint8 key[32],
                         const guint8 nonce[24]);
void crypto_aead_init_djb (crypto_aead_ctx *ctx,
                           const guint8 key[32],
                           const guint8 nonce[8]);
void crypto_aead_init_ietf (crypto_aead_ctx *ctx,
                            const guint8 key[32],
                            const guint8 nonce[12]);

void crypto_aead_write (crypto_aead_ctx *ctx,
                        guint8 *cipher_text,
                        guint8 mac[16],
                        const guint8 *ad,
                        gsize ad_size,
                        const guint8 *plain_text,
                        gsize text_size);
gint crypto_aead_read (crypto_aead_ctx *ctx,
                       guint8 *plain_text,
                       const guint8 mac[16],
                       const guint8 *ad,
                       gsize ad_size,
                       const guint8 *cipher_text,
                       gsize text_size);

// General purpose hash (BLAKE2b)
// ------------------------------

// Direct interface
void crypto_blake2b (guint8 *hash, gsize hash_size, const guint8 *message, gsize message_size);

void crypto_blake2b_keyed (guint8 *hash, gsize hash_size, const guint8 *key, gsize key_size, const guint8 *message, gsize message_size);

// Incremental interface
typedef struct
{
  // Do not rely on the size or contents of this type,
  // for they may change without notice.
  guint64 hash[8];
  guint64 input_offset[2];
  guint64 input[16];
  gsize input_idx;
  gsize hash_size;
} crypto_blake2b_ctx;

void crypto_blake2b_init (crypto_blake2b_ctx *ctx, gsize hash_size);
void crypto_blake2b_keyed_init (crypto_blake2b_ctx *ctx, gsize hash_size, const guint8 *key, gsize key_size);
void crypto_blake2b_update (crypto_blake2b_ctx *ctx,
                            const guint8 *message,
                            gsize message_size);
void crypto_blake2b_final (crypto_blake2b_ctx *ctx, guint8 *hash);

// Password key derivation (Argon2)
// --------------------------------
#define CRYPTO_ARGON2_D 0
#define CRYPTO_ARGON2_I 1
#define CRYPTO_ARGON2_ID 2

typedef struct
{
  guint32 algorithm; // Argon2d, Argon2i, Argon2id
  guint32 nb_blocks; // memory hardness, >= 8 * nb_lanes
  guint32 nb_passes; // CPU hardness, >= 1 (>= 3 recommended for Argon2i)
  guint32 nb_lanes;  // parallelism level (single threaded anyway)
} crypto_argon2_config;

typedef struct
{
  const guint8 *pass;
  const guint8 *salt;
  guint32 pass_size;
  guint32 salt_size; // 16 bytes recommended
} crypto_argon2_inputs;

typedef struct
{
  const guint8 *key; // may be NULL if no key
  const guint8 *ad;  // may be NULL if no additional data
  guint32 key_size;  // 0 if no key (32 bytes recommended otherwise)
  guint32 ad_size;   // 0 if no additional data
} crypto_argon2_extras;

extern const crypto_argon2_extras crypto_argon2_no_extras;

void crypto_argon2 (guint8 *hash, guint32 hash_size, void *work_area, crypto_argon2_config config, crypto_argon2_inputs inputs, crypto_argon2_extras extras);

// Key exchange (X-25519)
// ----------------------

// Shared secrets are not quite random.
// Hash them to derive an actual shared key.
void crypto_x25519_public_key (guint8 public_key[32],
                               const guint8 secret_key[32]);
void crypto_x25519 (guint8 raw_shared_secret[32],
                    const guint8 your_secret_key[32],
                    const guint8 their_public_key[32]);

// Conversion to EdDSA
void crypto_x25519_to_eddsa (guint8 eddsa[32], const guint8 x25519[32]);

// scalar "division"
// Used for OPRF.  Be aware that exponential blinding is less secure
// than Diffie-Hellman key exchange.
void crypto_x25519_inverse (guint8 blind_salt[32],
                            const guint8 private_key[32],
                            const guint8 curve_point[32]);

// "Dirty" versions of x25519_public_key().
// Use with crypto_elligator_rev().
// Leaks 3 bits of the private key.
void crypto_x25519_dirty_small (guint8 pk[32], const guint8 sk[32]);
void crypto_x25519_dirty_fast (guint8 pk[32], const guint8 sk[32]);

// Signatures
// ----------

// EdDSA with curve25519 + BLAKE2b
void crypto_eddsa_key_pair (guint8 secret_key[64],
                            guint8 public_key[32],
                            guint8 seed[32]);
void crypto_eddsa_sign (guint8 signature[64],
                        const guint8 secret_key[64],
                        const guint8 *message,
                        gsize message_size);
gint crypto_eddsa_check (const guint8 signature[64],
                         const guint8 public_key[32],
                         const guint8 *message,
                         gsize message_size);

// Conversion to X25519
void crypto_eddsa_to_x25519 (guint8 x25519[32], const guint8 eddsa[32]);

// EdDSA building blocks
void crypto_eddsa_trim_scalar (guint8 out[32], const guint8 in[32]);
void crypto_eddsa_reduce (guint8 reduced[32], const guint8 expanded[64]);
void crypto_eddsa_mul_add (guint8 r[32],
                           const guint8 a[32],
                           const guint8 b[32],
                           const guint8 c[32]);
void crypto_eddsa_scalarbase (guint8 point[32], const guint8 scalar[32]);
gint crypto_eddsa_check_equation (const guint8 signature[64],
                                  const guint8 public_key[32],
                                  const guint8 h_ram[32]);

// Chacha20
// --------

// Specialised hash.
// Used to hash X25519 shared secrets.
void crypto_chacha20_h (guint8 out[32],
                        const guint8 key[32],
                        const guint8 in[16]);

// Unauthenticated stream cipher.
// Don't forget to add authentication.
guint64 crypto_chacha20_djb (guint8 *cipher_text,
                             const guint8 *plain_text,
                             gsize text_size,
                             const guint8 key[32],
                             const guint8 nonce[8],
                             guint64 ctr);
guint32 crypto_chacha20_ietf (guint8 *cipher_text,
                              const guint8 *plain_text,
                              gsize text_size,
                              const guint8 key[32],
                              const guint8 nonce[12],
                              guint32 ctr);
guint64 crypto_chacha20_x (guint8 *cipher_text,
                           const guint8 *plain_text,
                           gsize text_size,
                           const guint8 key[32],
                           const guint8 nonce[24],
                           guint64 ctr);

// Poly 1305
// ---------

// This is a *one time* authenticator.
// Disclosing the mac reveals the key.
// See crypto_lock() on how to use it properly.

// Direct interface
void crypto_poly1305 (guint8 mac[16],
                      const guint8 *message,
                      gsize message_size,
                      const guint8 key[32]);

// Incremental interface
typedef struct
{
  // Do not rely on the size or contents of this type,
  // for they may change without notice.
  guint8 c[16];   // chunk of the message
  gsize c_idx;    // How many bytes are there in the chunk.
  guint32 r[4];   // constant multiplier (from the secret key)
  guint32 pad[4]; // random number added at the end (from the secret key)
  guint32 h[5];   // accumulated hash
} crypto_poly1305_ctx;

void crypto_poly1305_init (crypto_poly1305_ctx *ctx, const guint8 key[32]);
void crypto_poly1305_update (crypto_poly1305_ctx *ctx,
                             const guint8 *message,
                             gsize message_size);
void crypto_poly1305_final (crypto_poly1305_ctx *ctx, guint8 mac[16]);

// Elligator 2
// -----------

// Elligator mappings proper
void crypto_elligator_map (guint8 curve[32], const guint8 hidden[32]);
gint crypto_elligator_rev (guint8 hidden[32], const guint8 curve[32], guint8 tweak);

// Easy to use key pair generation
void crypto_elligator_key_pair (guint8 hidden[32], guint8 secret_key[32], guint8 seed[32]);

#ifdef __cplusplus
}
#endif

#endif // MONOCYPHER_H
