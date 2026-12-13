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

MAC = "AA:BB:CC:DD:EE:FF"


class TetherTest(unittest.TestCase):
    def test_never_locks_before_the_flipper_was_seen(self):
        t = hk.Tether(grace_s=20)
        self.assertFalse(t.tick(1000))

    def test_locks_once_after_grace(self):
        t = hk.Tether(grace_s=20)
        t.seen(100)
        self.assertFalse(t.tick(119))
        self.assertTrue(t.tick(120))
        self.assertFalse(t.tick(200), "must not re-lock while still away")

    def test_returning_rearms(self):
        t = hk.Tether(grace_s=20)
        t.seen(100)
        self.assertTrue(t.tick(130))
        t.seen(300)
        self.assertFalse(t.tick(310))
        self.assertTrue(t.tick(321))

    def test_disabled_never_locks_and_needs_a_fresh_sighting(self):
        t = hk.Tether(grace_s=20)
        t.seen(100)
        self.assertFalse(t.tick(500, enabled=False))
        self.assertFalse(
            t.tick(600, enabled=True), "re-enable must wait for a new sighting"
        )
        t.seen(700)
        self.assertTrue(t.tick(721))


class ParseTest(unittest.TestCase):
    def test_rssi_forms(self):
        self.assertEqual(
            hk.parse_sighting(f"[CHG] Device {MAC} RSSI: 0xffffffb5 (-75)", MAC),
            (True, -75),
        )
        self.assertEqual(
            hk.parse_sighting(f"[CHG] Device {MAC} RSSI: -61", MAC), (True, -61)
        )

    def test_line_without_rssi_counts_as_seen(self):
        self.assertEqual(
            hk.parse_sighting(f"[NEW] Device {MAC} Oaspote", MAC), (True, None)
        )

    def test_other_devices_and_case(self):
        self.assertEqual(
            hk.parse_sighting("[CHG] Device 11:22:33:44:55:66 RSSI: -40", MAC),
            (False, None),
        )
        self.assertEqual(
            hk.parse_sighting(f"[CHG] Device {MAC.lower()} RSSI: -40", MAC), (True, -40)
        )

    def test_ansi_noise_is_ignored(self):
        line = f"\x1b[0;93m[CHG]\x1b[0m Device {MAC} RSSI: -70"
        self.assertEqual(hk.parse_sighting(line, MAC), (True, -70))

    def test_disappearance_is_not_a_sighting(self):
        self.assertEqual(
            hk.parse_sighting(f"[DEL] Device {MAC} Oaspote", MAC), (False, None)
        )

    def test_rssi_floor(self):
        self.assertTrue(hk.counts_as_near((True, -70), rssi_floor=-80))
        self.assertFalse(hk.counts_as_near((True, -90), rssi_floor=-80))
        self.assertTrue(hk.counts_as_near((True, None), rssi_floor=-80))
        self.assertFalse(hk.counts_as_near((False, None), rssi_floor=-80))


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
    STOCK = (
        "#%PAM-1.0\n"
        "auth       required                    pam_faillock.so preauth silent deny=10 unlock_time=120\n"
        "-auth      [success=2 default=ignore]  pam_systemd_home.so\n"
        "auth       [success=1 default=bad]     pam_unix.so try_first_pass nullok\n"
        "auth       [default=die]               pam_faillock.so authfail deny=10 unlock_time=120\n"
        "auth       optional                    pam_permit.so\n"
        "auth       required                    pam_env.so\n"
        "auth       required                    pam_faillock.so authsucc\n"
        "account    include                     system-local-login\n"
    )

    def test_insert_after_preauth_and_jump_lands_on_permit(self):
        out = hk.pam_with_tap_in(self.STOCK)
        lines = out.splitlines()
        i = next(
            n
            for n, l in enumerate(lines)
            if "pam_u2f.so" in l and not l.startswith("#")
        )
        self.assertIn("[success=3 default=ignore]", lines[i])
        self.assertIn("pam_permit.so", lines[i + 4])
        self.assertIn("pam_unix.so", out, "password path must stay")
        self.assertTrue(
            lines[i - 1].startswith("#"), "marker sits on its own comment line"
        )
        self.assertIn("preauth", lines[i - 2])

    def test_never_succeeds_without_an_enrolled_key(self):
        line = next(
            l for l in hk.pam_with_tap_in(self.STOCK).splitlines() if "pam_u2f.so" in l
        )
        self.assertNotIn("nouserok", line)
        self.assertNotIn("#", line, "no trailing comments on a PAM rule")

    def test_idempotent_and_removable(self):
        once = hk.pam_with_tap_in(self.STOCK)
        self.assertEqual(hk.pam_with_tap_in(once), once)
        self.assertEqual(hk.pam_without_tap_in(once), self.STOCK)

    def test_refuses_unexpected_layout(self):
        with self.assertRaises(ValueError):
            hk.pam_with_tap_in("auth required pam_unix.so\n")


if __name__ == "__main__":
    unittest.main()
