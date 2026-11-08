"""Collects check results and prints them. A test exits with code 1 when any check failed."""
import time


class Report:
    def __init__(self, title):
        self.title = title
        self.rows = []  # (section, check, passed, detail)
        self.section = ""
        self.started = time.perf_counter()

    def begin(self, section):
        self.section = section
        print(f"\n== {section}", flush=True)

    def check(self, name, passed, detail=""):
        self.rows.append((self.section, name, bool(passed), detail))
        print(f"  {'PASS' if passed else 'FAIL'}  {name}  {detail}", flush=True)
        return passed

    def error(self, name, exception):
        """Records a step that raised, so the remaining sections still run."""
        return self.check(name, False, f"{type(exception).__name__}: {exception}")

    def failed(self):
        return [row for row in self.rows if not row[2]]

    def summary(self):
        failed = self.failed()
        seconds = time.perf_counter() - self.started
        print(f"\n{self.title}: {len(self.rows) - len(failed)}/{len(self.rows)} checks passed in {seconds:.0f} s")
        for section, name, _, detail in failed:
            print(f"  FAILED  [{section}] {name}  {detail}")
        return 1 if failed else 0
