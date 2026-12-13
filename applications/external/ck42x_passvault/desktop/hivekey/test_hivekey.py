#!/usr/bin/env python3
"""Behavior tests for the HiveKey desktop companion (stdlib only)."""
import importlib.machinery
import pathlib
import types
import unittest

HERE = pathlib.Path(__file__).resolve().parent
_loader = importlib.machinery.SourceFileLoader("hivekey", str(HERE / "hivekey"))
hk = types.ModuleType(_loader.name)
_loader.exec_module(hk)


class PlugTest(unittest.TestCase):
    """Plug in a HiveKey: unlock if locked. Pull it: lock. Nothing else moves."""

    def test_plug_into_locked_pc_unlocks_and_unplug_locks(self):
        p = hk.Plug()
        self.assertIsNone(p.step(hivekey=False, locked=True))
        self.assertEqual(p.step(hivekey=True, locked=True), "unlock")
        self.assertIsNone(p.step(hivekey=True, locked=False), "one poke per plug")
        self.assertEqual(p.step(hivekey=False, locked=False), "lock")
        self.assertIsNone(p.step(hivekey=False, locked=True), "lock fires once")

    def test_plug_into_unlocked_pc_still_arms_the_unplug_lock(self):
        p = hk.Plug()
        self.assertIsNone(p.step(hivekey=True, locked=False))
        self.assertEqual(p.step(hivekey=False, locked=False), "lock")

    def test_key_in_means_open_even_after_an_idle_lock(self):
        p = hk.Plug()
        p.step(hivekey=True, locked=True)
        p.step(hivekey=True, locked=False)
        self.assertEqual(
            p.step(hivekey=True, locked=True), "unlock", "idle lock with key in reopens"
        )
        self.assertEqual(p.step(hivekey=False, locked=True), "lock")
        self.assertEqual(p.step(hivekey=True, locked=True), "unlock")

    def test_disabled_does_nothing_and_forgets_the_arm(self):
        p = hk.Plug()
        p.step(hivekey=True, locked=False)
        self.assertIsNone(p.step(hivekey=False, locked=False, enabled=False))
        self.assertIsNone(p.step(hivekey=True, locked=True, enabled=False))
        self.assertIsNone(p.step(hivekey=False, locked=True))


class DeviceTest(unittest.TestCase):
    def test_finds_flipper_u2f_hidraw_only(self):
        uevents = {
            "hidraw3": "HID_ID=0003:0000046D:0000C52B\nHID_NAME=Logitech USB Receiver\n",
            "hidraw10": "HID_ID=0003:00000483:00005741\nHID_NAME=Flipper Devices Inc. U2F Token\n",
        }
        self.assertEqual(hk.flipper_hidraws(uevents), ["/dev/hidraw10"])

    def test_hivekey_tag_from_fido2_token_info(self):
        info = "proto: 0x02\nversion strings: FIDO_2_0\nextension strings: hivekey\naaguid: 00\n"
        self.assertTrue(hk.is_hivekey_info(info))
        self.assertFalse(hk.is_hivekey_info("version strings: FIDO_2_0\naaguid: 00\n"))
        self.assertFalse(hk.is_hivekey_info(""))

    def test_enroll_command(self):
        cmd = hk.enroll_command(device=None)
        self.assertIn("-P", cmd, "plug-in unlock has no button press")
        self.assertIn("-opam://hivekey", cmd)
        self.assertIn("-ipam://hivekey", cmd)
        self.assertEqual(
            hk.enroll_command(device="/dev/hidraw10")[-2:], ["-d", "/dev/hidraw10"]
        )


class AuthfileTest(unittest.TestCase):
    A = "KHA,PKA,es256,+presence"
    B = "KHB,PKB,es256,+presence"

    def test_add_to_empty(self):
        self.assertEqual(hk.authfile_add("", "ck42x", self.A), f"ck42x:{self.A}\n")

    def test_add_appends_to_existing_user_and_keeps_others(self):
        text = f"other:X,Y,es256,+presence\nck42x:{self.A}\n"
        out = hk.authfile_add(text, "ck42x", self.B)
        self.assertIn(f"ck42x:{self.A}:{self.B}\n", out)
        self.assertIn("other:X,Y,es256,+presence\n", out)

    def test_add_is_idempotent(self):
        text = f"ck42x:{self.A}\n"
        self.assertEqual(hk.authfile_add(text, "ck42x", self.A), text)

    def test_remove_one_keeps_backup_key(self):
        text = f"ck42x:{self.A}:{self.B}\n"
        out, removed = hk.authfile_remove(text, "ck42x", "KHA")
        self.assertEqual(out, f"ck42x:{self.B}\n")
        self.assertEqual(removed, 1)

    def test_remove_last_drops_user_line(self):
        out, removed = hk.authfile_remove(f"ck42x:{self.A}\n", "ck42x", "KHA")
        self.assertEqual(out, "")
        self.assertEqual(removed, 1)

    def test_remove_unknown_is_noop(self):
        text = f"ck42x:{self.A}\n"
        self.assertEqual(hk.authfile_remove(text, "ck42x", "nope"), (text, 0))

    def test_pamu2fcfg_line_parsing(self):
        self.assertEqual(hk.credential_from_pamu2fcfg(f":{self.A}\n"), self.A)
        self.assertEqual(hk.credential_from_pamu2fcfg(f"ck42x:{self.A}\n"), self.A)
        with self.assertRaises(ValueError):
            hk.credential_from_pamu2fcfg("")


class PamTest(unittest.TestCase):
    """Plug-in unlock rides Omarchy's automatic (fingerprint) PAM flow; the password stack is untouched."""

    def rules(self):
        return [
            l.split()
            for l in hk.FINGERPRINT_PAM.splitlines()
            if l.strip() and not l.startswith("#")
        ]

    def test_announces_then_waits_then_asks_the_key(self):
        mods = [r[2] for r in self.rules() if r[0] == "auth"]
        self.assertEqual(mods, ["pam_echo.so", "pam_exec.so", "pam_u2f.so"])

    def test_only_the_key_can_grant(self):
        rules = {r[2]: r for r in self.rules() if r[0] == "auth"}
        self.assertEqual(rules["pam_u2f.so"][1], "required")
        self.assertNotIn("pam_permit.so", hk.FINGERPRINT_PAM)
        self.assertEqual(
            rules["pam_exec.so"][1], "requisite", "a waiter exit 0 must not grant auth"
        )
        self.assertIn(hk.WAITER_PATH, rules["pam_exec.so"])

    def test_key_line(self):
        u2f = next(" ".join(r) for r in self.rules() if r[2] == "pam_u2f.so")
        self.assertIn("origin=pam://hivekey", u2f)
        self.assertIn("appid=pam://hivekey", u2f)
        self.assertIn("userpresence=0", u2f)
        self.assertNotIn("nouserok", u2f)
        self.assertNotIn("cue", u2f)

    def test_marked_so_uninstall_never_removes_a_real_fingerprint_setup(self):
        self.assertIn(hk.PAM_MARK, hk.FINGERPRINT_PAM)
        self.assertTrue(hk.FINGERPRINT_PAM.startswith("#%PAM-1.0\n"))
        self.assertIn("account", hk.FINGERPRINT_PAM)

    def test_waiter_watches_the_flipper_u2f_node_and_times_out(self):
        self.assertIn("HID_ID=0003:00000483:00005741", hk.WAITER)
        self.assertIn("-r", hk.WAITER)
        self.assertIn("-w", hk.WAITER)
        self.assertIn("exit 1", hk.WAITER)
        self.assertIn(
            "PATH=/usr/bin:/bin", hk.WAITER, "pam_exec gives an empty environment"
        )

    def test_shim_satisfies_omarchy_probe(self):
        import re

        out = "\n".join(
            l.split("echo ", 1)[1].strip("'\"")
            for l in hk.FPRINTD_SHIM.splitlines()
            if "echo " in l
        )
        self.assertRegex(out, re.compile(r"^[ \t]*-[ \t]*#[0-9]+:", re.M))


if __name__ == "__main__":
    unittest.main()
