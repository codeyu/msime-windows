"""Check the production install order that protects user configuration."""

from pathlib import Path
import unittest


SCRIPT = (Path(__file__).resolve().parents[1] / "msime_setup.iss").read_text(encoding="utf-8")


def function_body(name: str, kind: str = "function") -> str:
    start = SCRIPT.index(f"{kind} {name}(")
    return SCRIPT[start : SCRIPT.index("\nend;", start)]


class CloudChoiceTests(unittest.TestCase):
    def test_migration_conflict_is_checked_before_stop_and_migration(self):
        prepare = function_body("PrepareToInstall")
        migrate = function_body("MigrateUserDataDir")

        self.assertLess(prepare.index("ConfigMigrationProblem("), prepare.index("StopImeProcesses;"))
        self.assertLess(migrate.index("ConfigMigrationProblem("), migrate.index("Log('Migrating user data"))
        self.assertIn("ConfigMigrationFailure(", migrate)
        self.assertIn("TranslationMigrationFailure(", migrate)

    def test_links_are_refused_before_anything_is_written(self):
        prepare = function_body("PrepareToInstall")
        for directory in ("GetDataDir('')", "ResolvePreviousDataDir"):
            check = prepare.index(f"DataDirLinkProblem({directory})")
            for step in ("DataDirRejectionReason(", "StopImeProcesses;", "MigrateUserDataDir(", "BackupChangedBundledSkins"):
                self.assertLess(check, prepare.index(step))

    def test_recursive_integrity_level_is_dropped_when_there_is_a_link(self):
        ensure = SCRIPT[SCRIPT.index("procedure EnsureImeUserDataDir;") :]
        ensure = ensure[: ensure.index("\nend;")]
        self.assertLess(ensure.index("FirstLinkIn(AppDataPath)"), ensure.index("/setintegritylevel"))
        self.assertIn("(OI)(CI)M' + Recurse + ' /C /Q'", ensure)

    def test_conflict_is_rejected_on_the_data_dir_page(self):
        self.assertIn("ConfigMigrationProblem(", function_body("NextButtonClick"))

    def test_cloud_choice_runs_after_required_post_install_steps(self):
        post_install = function_body("CurStepChanged", "procedure")
        for step in ("CreateWatchdogLogonTask;", "EnsureImeUserDataDir;", "'MetasequoiaImeWatchdog'"):
            self.assertLess(post_install.index(step), post_install.index("ApplyNetworkChoiceToUserConfig;"))


if __name__ == "__main__":
    unittest.main()
