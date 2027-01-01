#!/usr/bin/env python3
"""Copies the parts of ares that the Nintendo 64 core uses, and applies this project's few changes (patches/).

  vendor.py check               checks that src/ is the original source plus the patches, and nothing else
  vendor.py copy <ares folder>  copies the files again from a checkout, applies the patches, records the hashes
  vendor.py diff <ares folder>  writes patches/mesen.patch again, from the differences between the checkout and src/
  vendor.py sources             lists the files to compile (for the makefile)

The list of files is computed: the sources below, and every file of ares that they include, except for the headers that
Interface/compat replaces.
"""
import hashlib, os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TARGET = os.path.join(HERE, "src")
INTERFACE = os.path.join(HERE, "Interface")
COMPAT = os.path.join(INTERFACE, "compat")
PATCH = os.path.join(HERE, "patches", "mesen.patch")
SUMS = os.path.join(HERE, "SHA256SUMS")

N64 = "ares/n64/"
RDP = N64 + "vulkan/parallel-rdp/"
SOURCES = [N64 + name + ".cpp" for name in """
memory/memory system/system cartridge/cartridge cic/cic controller/controller dd/dd mi/mi vi/vi ai/ai pi/pi pif/pif ri/ri si/si
rdram/rdram cpu/cpu rsp/rsp rdp/rdp aleck64/aleck64
""".split()] + [RDP + name + ".cpp" for name in """
parallel-rdp/command_ring parallel-rdp/rdp_device parallel-rdp/rdp_dump_write parallel-rdp/rdp_renderer parallel-rdp/video_interface
vulkan/buffer vulkan/buffer_pool vulkan/command_buffer vulkan/command_pool vulkan/context vulkan/cookie vulkan/descriptor_set
vulkan/device vulkan/event_manager vulkan/fence vulkan/fence_manager vulkan/image vulkan/indirect_layout vulkan/memory_allocator
vulkan/pipeline_event vulkan/query_pool vulkan/render_pass vulkan/sampler vulkan/semaphore vulkan/semaphore_manager vulkan/shader
vulkan/texture/texture_format
util/arena_allocator util/logging util/thread_id util/aligned_alloc util/timer util/timeline_trace_file util/thread_name util/environment
""".split()] + [RDP + "volk/volk.c", "thirdparty/sljit/sljit_src/sljitLir.c"]
LICENSES = ["LICENSE", RDP + "LICENSE", "thirdparty/sljit/LICENSE"]
# Folders where an include is searched
ROOTS = ["ares", "nall", "thirdparty", "", RDP + "parallel-rdp", RDP + "volk", RDP + "vulkan", RDP + "vulkan-headers/include", RDP + "util"]
# Only for other systems, or for parts that aren't used
UNUSED = re.compile(r"libchdr|/macos/|/gb/|^ares/gb|tcptext|/http/|nall/smtp|fossilize|renderdoc|nall/cd|sljitNative(ARM_32|ARM_T2|MIPS|PPC|RISCV|S390X|LOONGARCH|X86_32)|vulkan_(android|directfb|fuchsia|ggp|ios|macos|metal|screen|vi|wayland|xcb|xlib|ohos|beta|xlib_xrandr)\.h|vk_icd")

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


def needed_files(root):
	"""Names of the files in src/"""
	needed = set()

	def add_includes(text, folder):
		for quote, include in INCLUDE.findall(text):
			if os.path.isfile(os.path.join(COMPAT, include)):
				continue
			for base in ([folder] if quote == '"' and folder is not None else []) + ROOTS:
				path = os.path.normpath(os.path.join(base, include)).replace(os.sep, "/")
				if not path.startswith("..") and os.path.isfile(os.path.join(root, path)):
					pending.append(path)
					break

	pending = list(SOURCES)
	for name in list_files(INTERFACE):
		add_includes(read(os.path.join(INTERFACE, name)).decode(), None)
	while pending:
		name = pending.pop()
		if name not in needed and not UNUSED.search(name):
			needed.add(name)
			add_includes(read(os.path.join(root, name)).decode("latin-1"), os.path.dirname(name))
	return sorted(needed | set(LICENSES))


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
	problems += [f"not from ares: {f}" for f in files if f not in expected]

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
	print("\n".join(problems) if problems else f"{len(files)} files: ares', {len(changed)} of them with the changes of patches/mesen.patch")
	return 1 if problems else 0


def copy(source):
	if os.path.isdir(TARGET) and check() != 0:
		print("src/ has changes that aren't in the patch: they would be lost. Use \"vendor.py diff\" first.")
		return 1
	names = needed_files(source)
	shutil.rmtree(TARGET, ignore_errors=True)
	with open(SUMS, "w", newline="\n") as f:
		for name in names:
			os.makedirs(os.path.dirname(os.path.join(TARGET, name)), exist_ok=True)
			shutil.copyfile(os.path.join(source, name), os.path.join(TARGET, name))
			f.write(f"{file_hash(read(os.path.join(source, name)))}  {name}\n")
	apply_patch(TARGET)
	print(f"{len(names)} files copied. New or removed source files must be changed in AresN64.vcxproj, too.")
	return 0


def diff(source):
	result = b""
	for name in needed_files(source):
		if os.path.isfile(os.path.join(TARGET, name)) and read(os.path.join(source, name)) != read(os.path.join(TARGET, name)):
			output = subprocess.run(["diff", "-u", "--label", "a/" + name, "--label", "b/" + name, os.path.join(source, name), os.path.join(TARGET, name)], capture_output=True)
			result += output.stdout
	os.makedirs(os.path.dirname(PATCH), exist_ok=True)
	with open(PATCH, "wb") as f:
		f.write(result)
	print(f"{len(patched_files())} changed files")
	return 0


if __name__ == "__main__":
	if len(sys.argv) == 2 and sys.argv[1] == "sources":
		print(" ".join(os.path.join(TARGET, name) for name in SOURCES))
		sys.exit(0)
	if len(sys.argv) == 2 and sys.argv[1] == "check":
		sys.exit(check())
	if len(sys.argv) == 3 and sys.argv[1] == "copy":
		sys.exit(copy(sys.argv[2]))
	if len(sys.argv) == 3 and sys.argv[1] == "diff":
		sys.exit(diff(sys.argv[2]))
	sys.exit(__doc__)
