"""五笔码表单独导出：安装时不选五笔就只还原主导出，两份接起来要等于原库。"""

import importlib.util
import sqlite3
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "pack-dictionary-source.py"
SPEC = importlib.util.spec_from_file_location("pack_dictionary_source", SCRIPT)
pack = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(pack)


def restore(*dumps: Path) -> sqlite3.Connection:
    """MetasequoiaImeDictionaryBuild.exe 的最小等价实现，夹具里没有需要转义的内容。"""
    connection = sqlite3.connect(":memory:")
    for dump in dumps:
        lines = iter(dump.read_text(encoding="utf-8").splitlines())
        assert next(lines) == "MSIME-DB-DUMP 1"
        for line in lines:
            directive, rest = line.split("\t", 1)
            if directive in "PS":
                connection.execute(rest)
                continue
            name, codecs, count = rest.split("\t")
            for _ in range(int(count)):
                row = [int(value) if codec == "i" else value for codec, value in zip(codecs, next(lines).split("\t"))]
                connection.execute(f'INSERT INTO "{name}" VALUES ({",".join("?" * len(row))})', row)
    return connection


def contents(connection: sqlite3.Connection) -> dict:
    names = [row[0] for row in connection.execute("SELECT name FROM sqlite_master WHERE type='table'")]
    result = {name: connection.execute(f'SELECT * FROM "{name}"').fetchall() for name in names}
    result["sqlite_stat1"].sort()
    result["indexes"] = sorted(connection.execute("SELECT name, tbl_name FROM sqlite_master WHERE type='index'"))
    return result


class PackWubiTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.source = self.root / "msime.db"
        with closing(sqlite3.connect(self.source)) as db:
            for table in ("tbl_1_n", *pack.WUBI_TABLES):
                db.execute(f"CREATE TABLE {table}(key TEXT, value TEXT, weight INTEGER)")
                db.executemany(f"INSERT INTO {table} VALUES (?,?,?)", [("a", table, 2), ("b", "你", 1)])
                db.execute(f"CREATE INDEX idx_{table} ON {table}(key)")
            db.execute("ANALYZE")
            db.commit()
        self.main = self.root / "msime.dump"
        self.wubi = self.root / pack.WUBI_DUMP
        self.main_rows = pack.dump_database(self.source, self.main, skip=pack.WUBI_TABLES)
        self.wubi_rows = pack.dump_database(self.source, self.wubi, only=pack.WUBI_TABLES)

    def test_both_dumps_together_restore_the_original(self):
        self.assertEqual((self.main_rows, self.wubi_rows), (2, 6))
        with closing(restore(self.main, self.wubi)) as restored, closing(sqlite3.connect(self.source)) as original:
            self.assertEqual(contents(restored), contents(original))

    def test_the_main_dump_alone_has_no_trace_of_wubi(self):
        self.assertNotIn("wubi", self.main.read_text(encoding="utf-8"))
        with closing(restore(self.main)) as restored:
            self.assertEqual(contents(restored)["tbl_1_n"], [("a", "tbl_1_n", 2), ("b", "你", 1)])

    def test_table_names_match_the_engine(self):
        header = (SCRIPT.parents[1] / "engine/core/wubi_profile.h").read_text(encoding="utf-8")
        for table in pack.WUBI_TABLES:
            self.assertIn(f'return "{table}";', header)
        self.assertEqual(header.count('return "wubi'), len(pack.WUBI_TABLES))


if __name__ == "__main__":
    unittest.main()
