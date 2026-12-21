#!/usr/bin/env python3
"""Host model for a persistent Monza 4QT read and bounded public restoration.

Run: python3 tools/test_monza_recovery_model.py
The wire evidence is the authorized bench credential in the adjacent JSON vector.
"""

from dataclasses import dataclass, field
from enum import Enum
import json
from pathlib import Path
import unittest


VECTOR = (
    Path(__file__).resolve().parent
    / "fixtures/uhf_current_test_credential_private_map.json"
)
PUBLIC = bytes.fromhex("00007238000078c6f76308d8")
PRIVATE = bytes.fromhex("31313130323139323938382d")
BASE_TID = bytes.fromhex("e2801105")
PASSWORD = bytes.fromhex("af73dbb2")
QT_MEM = 0x4000


class Profile(Enum):
    UNKNOWN = 0
    PUBLIC = 1
    PRIVATE = 2


class Outcome(Enum):
    READ_AND_RELOCKED = 1
    RELOCKED = 2
    CONFIRMED_PUBLIC_NO_READ = 3
    MAY_BE_PRIVATE = 4
    NO_AUTHORIZATION = 5
    MULTIPLE_TAGS = 6
    READ_RELOCK_UNCONFIRMED = 7


def frame_payload(raw_hex, opcode):
    raw = bytes.fromhex(raw_hex)
    assert len(raw) >= 7 and raw[0] == 0xBB and raw[1] == 1
    assert raw[2] == opcode and raw[-1] == 0x7E
    assert len(raw) == 7 + int.from_bytes(raw[3:5], "big")
    assert raw[-2] == sum(raw[1:-2]) & 0xFF
    return raw[5:-2]


def memory_data(raw_hex, words):
    data = frame_payload(raw_hex, 0x39)
    ul = data[0]
    assert len(data) == 1 + ul + words * 2
    return data[1 + ul :]


def sam_id(base_tid, public_epc):
    if len(base_tid) != 4 or len(public_epc) != 12:
        raise ValueError("Monza SAM ID requires base TID and public EPC")
    return base_tid + public_epc


@dataclass
class FakeTag:
    profile: Profile
    public_epc: bytes = PUBLIC
    private_epc: bytes = PRIVATE
    base_tid: bytes = BASE_TID
    qt_sr: int = 0
    in_field: bool = True
    authorized: bool = True
    other_supported_tags: int = 0
    lose_private_reply: bool = False
    lose_public_reply: bool = False
    private_write_fails: bool = False
    public_write_failures: int = 0
    read_fails: bool = False
    remove_after_private_write: bool = False
    remove_during_read: bool = False
    cancel_after_private_write: bool = False
    rf_off_fails: bool = False
    wrong_qt_control: bool = False
    events: list[str] = field(default_factory=list)

    def observe(self):
        self.events.append("observe")
        if not self.in_field:
            return Profile.UNKNOWN
        return self.profile

    def get_sam_id(self):
        self.events.append("derive_sam_id")
        if self.profile == Profile.PRIVATE:
            # Private map: read TID bank words 0..1 and 6..11 without a password.
            return sam_id(self.base_tid, self.public_epc)
        if self.profile == Profile.PUBLIC:
            # Public map: inventory EPC plus base TID words 0..1.
            return sam_id(self.base_tid, self.public_epc)
        return None

    def authorize(self, candidate_id):
        self.events.append("authorize")
        return (
            PASSWORD
            if self.authorized
            and candidate_id == sam_id(self.base_tid, self.public_epc)
            else None
        )

    def qt_read(self, password):
        self.events.append("qt_read")
        if not self.in_field or password != PASSWORD:
            return None
        if self.wrong_qt_control:
            return self.qt_sr | (0 if self.profile == Profile.PUBLIC else QT_MEM)
        return self.qt_sr | (QT_MEM if self.profile == Profile.PUBLIC else 0)

    def write_private(self, password, control):
        self.events.append("write_private")
        if not self.in_field or password != PASSWORD or self.private_write_fails:
            return False
        assert control == self.qt_sr
        self.profile = Profile.PRIVATE
        if self.remove_after_private_write:
            self.in_field = False
        return not self.lose_private_reply

    def verify_private(self, password, candidate_id):
        self.events.append("verify_private")
        return (
            self.observe() == Profile.PRIVATE
            and self.get_sam_id() == candidate_id
            and self.qt_read(password) == self.qt_sr
        )

    def read_data(self):
        self.events.append("read_data")
        if self.remove_during_read:
            self.in_field = False
        return self.in_field and self.profile == Profile.PRIVATE and not self.read_fails

    def write_public(self, password, control):
        self.events.append("write_public")
        if not self.in_field or password != PASSWORD:
            return False
        if self.public_write_failures:
            self.public_write_failures -= 1
            return False
        assert control == self.qt_sr | QT_MEM
        self.profile = Profile.PUBLIC
        return not self.lose_public_reply

    def verify_public(self, password, candidate_id):
        self.events.append("verify_public")
        return (
            self.observe() == Profile.PUBLIC
            and self.get_sam_id() == candidate_id
            and self.qt_read(password) == self.qt_sr | QT_MEM
        )

    def rf_off(self):
        self.events.append("rf_off")
        return not self.rf_off_fails


def run(tag, *, read_data=True):
    """Model the product transaction. A missing write reply never proves failure."""
    if tag.other_supported_tags:
        tag.rf_off()
        return Outcome.MULTIPLE_TAGS
    initial = tag.observe()
    if initial == Profile.UNKNOWN:
        tag.rf_off()
        return Outcome.MAY_BE_PRIVATE
    candidate_id = tag.get_sam_id()
    password = tag.authorize(candidate_id)
    if password is None:
        tag.rf_off()
        return Outcome.NO_AUTHORIZATION
    control = tag.qt_read(password)
    if control is None or bool(control & QT_MEM) != (initial == Profile.PUBLIC):
        tag.rf_off()
        return Outcome.MAY_BE_PRIVATE
    original_sr = control & 0x8000
    changed_or_initially_private = initial == Profile.PRIVATE
    data_ok = False
    public_confirmed = False
    try:
        if initial == Profile.PUBLIC and read_data:
            changed_or_initially_private = (
                True  # Set before sending; the reply can be lost.
            )
            tag.write_private(password, original_sr)
        if changed_or_initially_private and tag.verify_private(password, candidate_id):
            if read_data and not tag.cancel_after_private_write:
                data_ok = tag.read_data()
        if changed_or_initially_private:
            # First check the actual map. A previous write may have worked without a reply.
            for _ in range(3):
                if tag.verify_public(password, candidate_id):
                    public_confirmed = True
                    break
                tag.write_public(password, original_sr | QT_MEM)
                if tag.verify_public(password, candidate_id):
                    public_confirmed = True
                    break
        else:
            public_confirmed = tag.verify_public(password, candidate_id)
    finally:
        idle = tag.rf_off()
    if read_data and data_ok:
        return (
            Outcome.READ_AND_RELOCKED
            if public_confirmed
            else Outcome.READ_RELOCK_UNCONFIRMED
        )
    if not public_confirmed or not idle:
        return Outcome.MAY_BE_PRIVATE
    if initial == Profile.PRIVATE:
        return Outcome.RELOCKED
    return Outcome.CONFIRMED_PUBLIC_NO_READ


class RecoveryTests(unittest.TestCase):
    def test_wire_vector_derives_same_sam_id_from_both_maps(self):
        events = {
            event["name"]: event for event in json.loads(VECTOR.read_text())["events"]
        }
        tid = memory_data(events["private_tid_without_password"]["rx"][0], 6)
        epc = memory_data(events["public_epc_without_password"]["rx"][0], 6)
        self.assertEqual(tid[:4], BASE_TID)
        self.assertEqual(epc, PUBLIC)
        self.assertEqual(
            sam_id(tid[:4], epc), bytes.fromhex("e280110500007238000078c6f76308d8")
        )
        self.assertEqual(events["public_tid_0_5_without_password"]["rx"][0][4:6], "ff")
        self.assertTrue(json.loads(VECTOR.read_text())["restored_public"])

    def test_generic_sam_id_has_no_bench_prefix(self):
        self.assertEqual(
            sam_id(
                bytes.fromhex("e2801105"), bytes.fromhex("123456789abcdef001234567")
            ),
            bytes.fromhex("e2801105123456789abcdef001234567"),
        )

    def test_public_start_success_and_sr_preserved(self):
        tag = FakeTag(Profile.PUBLIC, qt_sr=0x8000)
        self.assertEqual(run(tag), Outcome.READ_AND_RELOCKED)
        self.assertEqual(tag.profile, Profile.PUBLIC)
        self.assertLess(
            tag.events.index("authorize"), tag.events.index("write_private")
        )
        self.assertLess(tag.events.index("read_data"), tag.events.index("write_public"))

    def test_private_start_reuses_sam_id_and_relocks(self):
        tag = FakeTag(Profile.PRIVATE)
        self.assertEqual(run(tag), Outcome.READ_AND_RELOCKED)
        self.assertNotIn("write_private", tag.events)
        self.assertEqual(tag.profile, Profile.PUBLIC)

    def test_relock_only_from_private_start(self):
        tag = FakeTag(Profile.PRIVATE)
        self.assertEqual(run(tag, read_data=False), Outcome.RELOCKED)
        self.assertNotIn("read_data", tag.events)

    def test_lost_write_replies_require_state_readback(self):
        tag = FakeTag(Profile.PUBLIC, lose_private_reply=True, lose_public_reply=True)
        self.assertEqual(run(tag), Outcome.READ_AND_RELOCKED)
        self.assertEqual(tag.events.count("write_public"), 1)

    def test_failed_private_write_does_not_claim_read(self):
        tag = FakeTag(Profile.PUBLIC, private_write_fails=True)
        self.assertEqual(run(tag), Outcome.CONFIRMED_PUBLIC_NO_READ)
        self.assertNotIn("read_data", tag.events)

    def test_private_read_failure_still_relocks(self):
        tag = FakeTag(Profile.PUBLIC, read_fails=True)
        self.assertEqual(run(tag), Outcome.CONFIRMED_PUBLIC_NO_READ)
        self.assertEqual(tag.profile, Profile.PUBLIC)

    def test_locking_failure_warns_and_second_visit_recovers(self):
        tag = FakeTag(Profile.PUBLIC, public_write_failures=3)
        self.assertEqual(run(tag), Outcome.READ_RELOCK_UNCONFIRMED)
        self.assertEqual(tag.profile, Profile.PRIVATE)
        self.assertEqual(tag.events.count("write_public"), 3)
        tag.events.clear()
        self.assertEqual(run(tag, read_data=False), Outcome.RELOCKED)
        self.assertEqual(tag.profile, Profile.PUBLIC)

    def test_transient_locking_failure_succeeds_within_bound(self):
        tag = FakeTag(Profile.PUBLIC, public_write_failures=2)
        self.assertEqual(run(tag), Outcome.READ_AND_RELOCKED)
        self.assertEqual(tag.events.count("write_public"), 3)
        self.assertEqual(tag.profile, Profile.PUBLIC)

    def test_control_mismatch_never_writes(self):
        tag = FakeTag(Profile.PUBLIC, wrong_qt_control=True)
        self.assertEqual(run(tag), Outcome.MAY_BE_PRIVATE)
        self.assertNotIn("write_private", tag.events)

    def test_rf_off_failure_does_not_hide_a_completed_read(self):
        tag = FakeTag(Profile.PUBLIC, rf_off_fails=True)
        self.assertEqual(run(tag), Outcome.READ_AND_RELOCKED)
        self.assertEqual(tag.profile, Profile.PUBLIC)

    def test_removal_after_unlock_warns_and_returned_tag_relocks(self):
        tag = FakeTag(Profile.PUBLIC, remove_after_private_write=True)
        self.assertEqual(run(tag), Outcome.MAY_BE_PRIVATE)
        self.assertEqual(tag.profile, Profile.PRIVATE)
        tag.in_field = True
        tag.events.clear()
        self.assertEqual(run(tag, read_data=False), Outcome.RELOCKED)

    def test_removal_during_read_still_attempts_relock(self):
        tag = FakeTag(Profile.PUBLIC, remove_during_read=True)
        self.assertEqual(run(tag), Outcome.MAY_BE_PRIVATE)
        self.assertEqual(tag.events.count("write_public"), 3)

    def test_wrong_password_and_multiple_tags_never_write(self):
        for tag, expected in (
            (FakeTag(Profile.PRIVATE, authorized=False), Outcome.NO_AUTHORIZATION),
            (FakeTag(Profile.PUBLIC, other_supported_tags=1), Outcome.MULTIPLE_TAGS),
        ):
            self.assertEqual(run(tag), expected)
            self.assertNotIn("write_private", tag.events)
            self.assertNotIn("write_public", tag.events)

    def test_cancel_after_unlock_still_relocks(self):
        tag = FakeTag(Profile.PUBLIC, cancel_after_private_write=True)
        self.assertEqual(run(tag), Outcome.CONFIRMED_PUBLIC_NO_READ)
        self.assertEqual(tag.profile, Profile.PUBLIC)


if __name__ == "__main__":
    unittest.main(verbosity=2)
