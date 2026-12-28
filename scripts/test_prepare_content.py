"""Verify that only the obsolete header can change during world rehydration."""
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
import zlib

from prepare_content import needs_world_upgrade, upgrade_world
from storage_policy import parse_keep


def world(flags, payload=b"same terrain"):
    raw=bytearray(b"FZWQ"+struct.pack("<I",3)+bytes(152)+struct.pack("<I",flags)+payload)
    struct.pack_into("<I",raw,8,zlib.crc32(memoryview(raw)[12:]))
    return bytes(raw)


class WorldUpgradeTest(unittest.TestCase):
    def setUp(self):
        tmp=TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.target=self.root/"assets/maps/example/world.fzwq"
        self.target.parent.mkdir(parents=True)
        self.candidate=self.target.with_name("replacement")

    def test_exact_upgrade_keeps_a_copy(self):
        for old in (0,1):
            with self.subTest(old=old):
                original=world(old)
                updated=world(0x01000010|old)
                self.target.write_bytes(original)
                self.candidate.write_bytes(updated)
                self.assertTrue(needs_world_upgrade(self.target))
                upgrade_world(self.root,self.target,self.candidate)
                self.assertFalse(needs_world_upgrade(self.target))
                self.assertEqual(self.target.read_bytes(),updated)
                backup=next(p for p in (self.root/"build/scratch").glob("world-upgrade-*/world.fzwq")
                            if p.read_bytes()==original)
                keep=parse_keep(backup.parent,root=self.root)
                self.assertIsNotNone(keep)
                self.assertTrue(keep.keep_blobs and not keep.invalid and not keep.expired)

    def test_modified_and_corrupt_files_are_never_overwritten(self):
        for original in (world(0,b"other ground"),world(1),world(2),world(0)[:-1]+b"!"):
            with self.subTest(original=original):
                self.target.write_bytes(original)
                self.candidate.write_bytes(world(0x01000010))
                with self.assertRaises(ValueError):
                    upgrade_world(self.root,self.target,self.candidate)
                self.assertEqual(self.target.read_bytes(),original)
                self.assertFalse((self.root/"build").exists())
