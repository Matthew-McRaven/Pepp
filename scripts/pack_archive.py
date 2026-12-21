#!/usr/bin/env python3
# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

import argparse
import io
import pathlib
import re
import sys
import tarfile

EXCLUDED_PATTERNS = (
    re.compile(r"\.DS_Store"),
    re.compile(r"\.idea"),
    re.compile(r"__pycache__"),
    re.compile(r"\..*_cache"),
    re.compile(r"\.pdf$"),
)


def is_excluded(path: pathlib.Path) -> bool:
  posix = path.as_posix()
  return any(pattern.search(posix) for pattern in EXCLUDED_PATTERNS)


def collect_entries(
    input_dirs: list[pathlib.Path],
    extra_files: list[tuple[str, pathlib.Path]],
) -> tuple[list[str], list[tuple[str, pathlib.Path]]]:
  dirs: set[str] = set()
  files: dict[str, pathlib.Path] = {}

  def register_parents(arcname: str) -> None:
    parent = pathlib.PurePosixPath(arcname).parent
    while str(parent) != ".":
      dirs.add(str(parent))
      parent = parent.parent

  for input_dir in input_dirs:
    if not input_dir.is_dir():
      raise ValueError(f"missing directory: {input_dir}")
    prefix = input_dir.resolve().name
    if prefix in dirs:
      raise ValueError(f"duplicate input directory name: {prefix}")
    dirs.add(prefix)

    for path in sorted(input_dir.rglob("*"), key=lambda p: p.relative_to(input_dir).as_posix()):
      rel = path.relative_to(input_dir)
      if is_excluded(rel) or not path.is_file():
        continue
      arcname = f"{prefix}/{rel.as_posix()}"
      files[arcname] = path
      register_parents(arcname)

  for arcname, disk_path in extra_files:
    if not disk_path.is_file():
      raise ValueError(f"missing file: {disk_path}")
    clean = arcname.replace("\\", "/").strip("/")
    if not clean:
      raise ValueError(f"empty archive path for {disk_path}")
    files[clean] = disk_path
    register_parents(clean)

  return sorted(dirs), sorted(files.items())


def build_tar_bytes(
    dirs: list[str],
    files: list[tuple[str, pathlib.Path]],
    normalize_lf: bool,
    deps: set[pathlib.Path],
) -> bytes:
  buf = io.BytesIO()
  with tarfile.open(fileobj=buf, mode="w", format=tarfile.USTAR_FORMAT) as tf:
    for dir_name in dirs:
      info = tarfile.TarInfo(name=dir_name)
      info.type = tarfile.DIRTYPE
      info.mode = 0o755
      info.uid = 0
      info.gid = 0
      info.uname = ""
      info.gname = ""
      info.mtime = 0
      tf.addfile(info)

    for arcname, disk_path in files:
      deps.add(disk_path.resolve())
      payload = disk_path.read_bytes()
      if normalize_lf:
        payload = payload.replace(b"\r\n", b"\n")
      info = tarfile.TarInfo(name=arcname)
      info.type = tarfile.REGTYPE
      info.size = len(payload)
      info.mode = 0o644
      info.uid = 0
      info.gid = 0
      info.uname = ""
      info.gname = ""
      info.mtime = 0
      tf.addfile(info, io.BytesIO(payload))

  return buf.getvalue()


def write_depfile(depfile: pathlib.Path, output: pathlib.Path, deps: set[pathlib.Path]) -> None:
  def escape_make(path: pathlib.Path) -> str:
    return path.as_posix().replace(" ", "\\ ")

  depfile.parent.mkdir(parents=True, exist_ok=True)
  sorted_deps = " ".join(escape_make(p) for p in sorted(deps))
  depfile.write_text(f"{escape_make(output)}: {sorted_deps}\n", encoding="utf-8")


def parse_file_arg(raw: str) -> tuple[str, pathlib.Path]:
  if "=" not in raw:
    raise argparse.ArgumentTypeError(f"expected ARCNAME=PATH, got {raw!r}")
  arcname, disk_path = raw.split("=", 1)
  return arcname, pathlib.Path(disk_path)


def main() -> int:
  parser = argparse.ArgumentParser(description="Pack directories into a deterministic ustar archive.")
  parser.add_argument("--output", required=True, type=pathlib.Path, help="Path to output .tar archive")
  parser.add_argument("--depfile", type=pathlib.Path, default=None, help="Optional Make/Ninja depfile output")
  parser.add_argument(
      "--file",
      dest="extra_files",
      action="append",
      default=[],
      type=parse_file_arg,
      metavar="ARCNAME=PATH",
      help="Include an individual file under ARCNAME in the archive",
  )
  parser.add_argument(
      "--no-normalize-lf",
      action="store_true",
      help="Keep raw file bytes instead of converting CRLF to LF",
  )
  parser.add_argument("dirs", nargs="*", type=pathlib.Path, help="Input directories to pack")
  args = parser.parse_args()

  if not args.dirs and not args.extra_files:
    parser.error("at least one directory or --file is required")

  dirs, files = collect_entries(args.dirs, args.extra_files)
  deps: set[pathlib.Path] = set()
  tar_bytes = build_tar_bytes(dirs, files, not args.no_normalize_lf, deps)

  if not args.output.is_file() or args.output.read_bytes() != tar_bytes:
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(tar_bytes)

  if args.depfile is not None:
    write_depfile(args.depfile, args.output, deps)
  return 0


if __name__ == "__main__":
  sys.exit(main())
