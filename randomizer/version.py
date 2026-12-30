"""This copy's release name, as on GitHub: rMAJOR or rMAJOR.MINOR.

- Major (r6 -> r7): a normal release. Race codes may change (LOGIC_VERSION),
  so everyone in a race needs the same major number.
- Minor (r6 -> r6.1): a hotfix that changes no race code and no save. r6.1
  races r6, and LOGIC_VERSION must stay the same.
- A new version is a test version first: a GitHub pre-release under its final
  name, made public once it has been tried (release.py).

Bump it before building the next release: the launcher's update check
compares it with the newest release that has a package for its platform, and
package.py names its zip/tar.gz after it. Windows and Linux packages built
from the same commit go on the same release (tag = RELEASE). Add the release
to CHANGELOG.md at the same time.
"""

import sys
from pathlib import Path

RELEASE = "r7.4"


def build_commit():
    """The commit this packaged copy was built from (package.py's build.txt), or ""."""
    if not getattr(sys, "frozen", False):
        return ""
    try:
        return (Path(sys.executable).parent / "build.txt").read_text(encoding="ascii").strip()
    except OSError:
        return ""
