#!/usr/bin/env python3
"""Copies the parts of Mednafen that the PlayStation core uses, and applies this project's few changes (patches/).

  vendor.py check                   checks that src/ is the original source plus the patches, and nothing else
  vendor.py copy <Mednafen folder>  copies the files again from a checkout, applies the patches, records the hashes
  vendor.py diff <Mednafen folder>  writes patches/mesen.patch again, from the differences between the checkout and src/

The list of files is computed: the sources below, and every file of Mednafen that they include, except for the headers that
Interface/compat replaces.
"""
import hashlib, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TARGET = os.path.join(HERE, "src")
COMPAT = os.path.join(HERE, "Interface", "compat")
PATCH = os.path.join(HERE, "patches", "mesen.patch")
SUMS = os.path.join(HERE, "SHA256SUMS")

# Not used: the debugger (debug.cpp and dis.cpp), Interface/ has its own
SOURCES = """
hash/sha256
psx/cdc psx/cpu psx/dma psx/frontio psx/gpu psx/gpu_line psx/gpu_polygon psx/gpu_sprite psx/gte psx/irq psx/mdec psx/psx psx/sio
psx/spu psx/timer
psx/input/dualanalog psx/input/dualshock psx/input/gamepad psx/input/guncon psx/input/justifier psx/input/memcard psx/input/mouse
psx/input/multitap psx/input/negcon
""".split()
# Included by the parts of psx.cpp that the patch removes
UNUSED = "PSFLoader.h player.h mempatcher.h cheat_formats/psx.h".split()

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)


def file_hash(data):
	return hashlib.sha256(data).hexdigest()


def read(path):
	with open(path, "rb") as f:
		return f.read()


def list_files(root):
	result = []
	for folder, _, names in os.walk(root):
		result += [os.path.relpath(os.path.join(folder, n), root).replace(os.sep, "/") for n in names if not n.endswith(".o")]
	return sorted(result)


def source_path(root, name):
	"""Mednafen's file for a name in src/: src/mednafen is Mednafen's folder src, so that <mednafen/...> works"""
	return os.path.join(root, "src", name[len("mednafen/"):]) if name.startswith("mednafen/") else os.path.join(root, name)


def needed_files(root):
	"""Names of the files in src/"""
	needed = set()

	def add_includes(text, folder):
		for quote, include in INCLUDE.findall(text):
			if include.startswith("mednafen/"):
				path = include[len("mednafen/"):]
			elif quote == '"':
				path = os.path.normpath(os.path.join(folder, include)).replace(os.sep, "/")
			else:
				continue
			if not path.startswith("..") and os.path.isfile(os.path.join(root, "src", path)) and not os.path.isfile(os.path.join(COMPAT, "mednafen", path)):
				pending.append(path)

	pending = [f + ".cpp" for f in SOURCES]
	for name in list_files(COMPAT):
		add_includes(read(os.path.join(COMPAT, name)).decode(), "..")
	while pending:
		name = pending.pop()
		if name not in needed and name not in UNUSED:
			needed.add(name)
			add_includes(read(os.path.join(root, "src", name)).decode("latin-1"), os.path.dirname(name))
	return sorted(["mednafen/" + name for name in needed] + ["COPYING"])


def patched_files():
	"""Names of the files that the patch changes"""
	return re.findall(r"^\+\+\+ b/(\S+)", read(PATCH).decode(), re.MULTILINE) if os.path.isfile(PATCH) else []


def apply_patch(root, reverse=False):
	if patched_files():
		subprocess.run(["patch", "-p1", "-s", "--binary", "--no-backup-if-mismatch"] + (["-R"] if reverse else []) + ["-i", PATCH], cwd=root, check=True)


def check():
	with open(SUMS) as f:
		expected = dict(reversed(line.rstrip("\n").split("  ", 1)) for line in f if line.strip())
	files = list_files(TARGET)
	problems = [f"missing: {f}" for f in expected if f not in files]
	problems += [f"not from Mednafen: {f}" for f in files if f not in expected]

	# The hashes are those of the original files: take this project's changes out of the changed ones first
	changed = [f for f in patched_files() if f in files]
	with tempfile.TemporaryDirectory() as temp:
		for name in changed:
			os.makedirs(os.path.dirname(os.path.join(temp, name)), exist_ok=True)
			shutil.copyfile(os.path.join(TARGET, name), os.path.join(temp, name))
		try:
			apply_patch(temp, reverse=True)
		except subprocess.CalledProcessError:
			problems.append("patches/mesen.patch isn't the difference between the original files and src/")
		for name in files:
			path = os.path.join(temp if name in changed else TARGET, name)
			if name in expected and file_hash(read(path)) != expected[name]:
				problems.append(f"modified: {name}")
	print("\n".join(problems) if problems else f"{len(files)} files: Mednafen's, {len(changed)} of them with the changes of patches/mesen.patch")
	return 1 if problems else 0


def copy(source):
	names = needed_files(source)
	shutil.rmtree(TARGET, ignore_errors=True)
	with open(SUMS, "w", newline="\n") as f:
		for name in names:
			os.makedirs(os.path.dirname(os.path.join(TARGET, name)), exist_ok=True)
			shutil.copyfile(source_path(source, name), os.path.join(TARGET, name))
			f.write(f"{file_hash(read(source_path(source, name)))}  {name}\n")
	apply_patch(TARGET)
	print(f"{len(names)} files copied. New or removed source files must be changed in MednafenPsx.vcxproj, too.")
	return 0


def diff(source):
	result = b""
	for name in needed_files(source):
		if read(source_path(source, name)) != read(os.path.join(TARGET, name)):
			output = subprocess.run(["diff", "-u", "--label", "a/" + name, "--label", "b/" + name, source_path(source, name), os.path.join(TARGET, name)], capture_output=True)
			result += output.stdout
	os.makedirs(os.path.dirname(PATCH), exist_ok=True)
	with open(PATCH, "wb") as f:
		f.write(result)
	print(f"{len(patched_files())} changed files")
	return 0


if __name__ == "__main__":
	if len(sys.argv) == 2 and sys.argv[1] == "check":
		sys.exit(check())
	if len(sys.argv) == 3 and sys.argv[1] == "copy":
		sys.exit(copy(sys.argv[2]))
	if len(sys.argv) == 3 and sys.argv[1] == "diff":
		sys.exit(diff(sys.argv[2]))
	sys.exit(__doc__)
