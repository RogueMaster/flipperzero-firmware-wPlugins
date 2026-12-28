#!/usr/bin/env python3
"""Host interoperability tests: production C parser, independent OpenSSL crypto adapter, Python client."""
import ctypes as C
import importlib.util
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location(
    "fps_host", ROOT / "tools/flipperpass_usb_input.py"
)
host = importlib.util.module_from_spec(spec)
spec.loader.exec_module(host)

# Model the existing fp_crypto API with an independent, real AES-GCM/HKDF
# implementation on the host. This does not test the Flipper HAL.
BRIDGE = r"""
#include "app/fp_import_protocol.h"
#include "crypto/fp_crypto.h"
#include "core/fp_memory.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

FpStatus fp_rng(void* out, size_t len) {
    return RAND_bytes(out, (int)len) == 1 ? FpStatusOk : FpStatusCrypto;
}
FpStatus fp_hkdf(const uint8_t* ikm,size_t ikm_len,const uint8_t* salt,size_t salt_len,
                const uint8_t* info,size_t info_len,uint8_t* out,size_t out_len) {
    uint8_t prk[32], block[128];
    unsigned n = 0;
    if(out_len != 32 || info_len >= sizeof(block)) return FpStatusInvalid;
    if(!HMAC(EVP_sha256(),salt,(int)salt_len,ikm,ikm_len,prk,&n) || n != 32)
        return FpStatusCrypto;
    memcpy(block,info,info_len); block[info_len] = 1;
    int ok = HMAC(EVP_sha256(),prk,32,block,info_len+1,out,&n) != NULL && n == 32;
    fp_secure_zero(prk,sizeof(prk)); fp_secure_zero(block,sizeof(block));
    return ok ? FpStatusOk : FpStatusCrypto;
}
FpStatus fp_aead_decrypt(const FpKey32* key,const uint8_t nonce[12],const uint8_t* aad,
                        size_t aad_len,const uint8_t* ct,size_t len,const uint8_t tag[16],
                        uint8_t* pt) {
    EVP_CIPHER_CTX* c = EVP_CIPHER_CTX_new();
    int n = 0, fin = 0;
    int ok = c && EVP_DecryptInit_ex(c,EVP_aes_256_gcm(),NULL,key->b,nonce) &&
        EVP_DecryptUpdate(c,NULL,&n,aad,(int)aad_len) &&
        EVP_DecryptUpdate(c,pt,&n,ct,(int)len) &&
        EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,(void*)tag) &&
        EVP_DecryptFinal_ex(c,pt+n,&fin) > 0;
    EVP_CIPHER_CTX_free(c);
    if(!ok) fp_secure_zero(pt,len);
    return ok ? FpStatusOk : FpStatusAuthFailed;
}
FpImportSession* bridge_begin(int mode) {
    FpImportSession* s = calloc(1,sizeof(*s));
    if(!s || fp_import_begin(s,(FpImportMode)mode)) { free(s); return NULL; }
    return s;
}
void bridge_free(FpImportSession* s) { fp_import_clear(s); free(s); }
const char* bridge_code(FpImportSession* s) { return s->code; }
void bridge_hello(FpImportSession* s,uint8_t* out) { fp_import_hello(s,out); }
int bridge_decode(FpImportSession* s,const uint8_t* p,size_t n) {
    if(n > sizeof(s->frame)) return FpStatusInvalid;
    memcpy(s->frame,p,n); s->length = n;
    return fp_import_decode(s);
}
const char* bridge_field(FpImportSession* s,int i) {
    const char* f[] = {s->pending.service,s->pending.login,s->pending.password,
                       s->pending.expected_domain};
    return f[i];
}
int bridge_safe_defaults(FpImportSession* s) {
    return !s->pending.id && s->pending.high_value;
}
int bridge_wiped(FpImportSession* s) {
    uint8_t k[sizeof(s->key)]={0}, id[FP_IMPORT_SESSION_SIZE]={0},
            frame[FP_IMPORT_FRAME_MAX]={0}, code[FP_IMPORT_CODE_SIZE+1]={0};
    return !memcmp(&s->key,k,sizeof(k)) && !memcmp(s->session_id,id,sizeof(id)) &&
           !memcmp(s->frame,frame,sizeof(frame)) && !memcmp(s->code,code,sizeof(code)) &&
           s->consumed && !s->length;
}
"""


class SecureImportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        temp = pathlib.Path(cls.temp.name)
        bridge = temp / "bridge.c"
        bridge.write_text(BRIDGE)
        lib = temp / "bridge.so"
        subprocess.run(
            [
                "cc",
                "-std=c11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-shared",
                "-fPIC",
                "-I",
                str(ROOT),
                str(bridge),
                str(ROOT / "app/fp_import_protocol.c"),
                str(ROOT / "core/fp_memory.c"),
                "-lcrypto",
                "-o",
                str(lib),
            ],
            check=True,
        )
        cls.c = C.CDLL(str(lib))
        cls.c.bridge_begin.argtypes = [C.c_int]
        cls.c.bridge_begin.restype = C.c_void_p
        cls.c.bridge_free.argtypes = [C.c_void_p]
        cls.c.bridge_code.argtypes = [C.c_void_p]
        cls.c.bridge_code.restype = C.c_char_p
        cls.c.bridge_hello.argtypes = [C.c_void_p, C.c_void_p]
        cls.c.bridge_decode.argtypes = [C.c_void_p, C.c_char_p, C.c_size_t]
        cls.c.bridge_decode.restype = C.c_int
        cls.c.bridge_field.argtypes = [C.c_void_p, C.c_int]
        cls.c.bridge_field.restype = C.c_char_p
        for name in ("bridge_safe_defaults", "bridge_wiped"):
            getattr(cls.c, name).argtypes = [C.c_void_p]
            getattr(cls.c, name).restype = C.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def session(self, mode):
        session = self.c.bridge_begin(mode)
        self.assertTrue(session)
        self.addCleanup(self.c.bridge_free, session)
        hello = C.create_string_buffer(host.HELLO_SIZE)
        self.c.bridge_hello(session, hello)
        secret = bytes.fromhex(self.c.bridge_code(session).decode("ascii"))
        sid = host.parse_hello(hello.raw, mode)
        return session, secret, sid

    def send(self, session, frame):
        return self.c.bridge_decode(session, frame, len(frame))

    def test_complete_record(self):
        session, secret, sid = self.session(host.MODE_RECORD)
        fields = ("GitHub", "dummy@example.test", "Fake!Test#Password", "example.test")
        frame = host.make_frame(
            secret, sid, host.MODE_RECORD, host.record_payload(*fields)
        )
        self.assertNotIn(fields[2].encode(), frame)
        self.assertEqual(self.send(session, frame), 0)
        self.assertEqual(
            [self.c.bridge_field(session, i).decode() for i in range(4)], list(fields)
        )
        self.assertTrue(self.c.bridge_safe_defaults(session))
        self.assertTrue(self.c.bridge_wiped(session))
        self.assertNotEqual(self.send(session, frame), 0)  # consumed

    def test_maximum_lengths_and_empty_optional_fields(self):
        for fields in (("x" * 32, "u" * 48, "p" * 64, "d" * 48), ("x", "", "p", "")):
            session, secret, sid = self.session(host.MODE_RECORD)
            frame = host.make_frame(
                secret, sid, host.MODE_RECORD, host.record_payload(*fields)
            )
            self.assertEqual(self.send(session, frame), 0)
            self.assertEqual(
                [self.c.bridge_field(session, i).decode() for i in range(4)],
                list(fields),
            )

    def test_password_only(self):
        session, secret, sid = self.session(host.MODE_PASSWORD)
        frame = host.make_frame(secret, sid, host.MODE_PASSWORD, b"x" * 64)
        self.assertEqual(self.send(session, frame), 0)
        self.assertEqual(self.c.bridge_field(session, 2), b"x" * 64)
        self.assertEqual(self.c.bridge_field(session, 0), b"")

    def test_tampering(self):
        # Flip each byte including version, mode, session ID, nonce, ciphertext and tag.
        for offset in range(36 + 12 + 16):
            session, secret, sid = self.session(host.MODE_PASSWORD)
            frame = bytearray(
                host.make_frame(secret, sid, host.MODE_PASSWORD, b"example-pass")
            )
            frame[offset] ^= 1
            self.assertNotEqual(self.send(session, bytes(frame)), 0, f"offset {offset}")
            self.assertTrue(self.c.bridge_wiped(session))
            self.assertEqual(self.c.bridge_field(session, 2), b"")

    def test_wrong_secret(self):
        session, secret, sid = self.session(host.MODE_PASSWORD)
        wrong = bytes([secret[0] ^ 1]) + secret[1:]
        self.assertNotEqual(
            self.send(
                session, host.make_frame(wrong, sid, host.MODE_PASSWORD, b"test")
            ),
            0,
        )

    def test_replay_new_session(self):
        old, secret, sid = self.session(host.MODE_RECORD)
        frame = host.make_frame(
            secret, sid, host.MODE_RECORD, host.record_payload("x", "", "p", "")
        )
        self.assertEqual(self.send(old, frame), 0)
        new, _, _ = self.session(host.MODE_RECORD)
        self.assertNotEqual(self.send(new, frame), 0)

    def test_truncation_and_trailing(self):
        for cut in (0, 1, 21, 35, 36, 52, -1):
            session, secret, sid = self.session(host.MODE_PASSWORD)
            frame = host.make_frame(secret, sid, host.MODE_PASSWORD, b"abc")
            self.assertNotEqual(self.send(session, frame[:cut]), 0)
        session, secret, sid = self.session(host.MODE_PASSWORD)
        frame = host.make_frame(secret, sid, host.MODE_PASSWORD, b"abc")
        self.assertNotEqual(self.send(session, frame + b"x"), 0)

    def test_invalid_authenticated_payloads(self):
        for payload in (
            b"\x00\x00\x01\x00px",
            b"\x01\x00\x00\x00px",
            b"\x01\x00\x01\x00x\x00",
            b"\x01\x00\x01\x00xyz",
            b"\x21\x00\x01\x00xx",
            b"\x01\x00\x01\x00x\xff",
        ):
            session, secret, sid = self.session(host.MODE_RECORD)
            self.assertNotEqual(
                self.send(
                    session, host.make_frame(secret, sid, host.MODE_RECORD, payload)
                ),
                0,
            )
            self.assertEqual(self.c.bridge_field(session, 2), b"")
        session, secret, sid = self.session(host.MODE_PASSWORD)
        self.assertNotEqual(
            self.send(
                session, host.make_frame(secret, sid, host.MODE_PASSWORD, b"a\x00b")
            ),
            0,
        )

    def test_mode_mismatch(self):
        session, secret, sid = self.session(host.MODE_RECORD)
        self.assertNotEqual(
            self.send(session, host.make_frame(secret, sid, host.MODE_PASSWORD, b"x")),
            0,
        )

    def test_client_limits(self):
        for fields in (
            ("", "", "p", ""),
            ("x", "", "", ""),
            ("x" * 33, "", "p", ""),
            ("x", "", "p" * 65, ""),
            ("x", "", "\n", ""),
        ):
            with self.assertRaises((ValueError, UnicodeEncodeError)):
                host.record_payload(*fields)


if __name__ == "__main__":
    unittest.main(verbosity=2)
