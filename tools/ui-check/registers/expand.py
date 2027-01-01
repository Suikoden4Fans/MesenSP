#!/usr/bin/env python3
"""Writes the observable properties of view models out: the application's build does this with a generator that is in a package, and this
test needs no packages.

  python3 tools/ui-check/registers/expand.py FOLDER FILE...
"""
import os
import re
import sys

PROPERTY = re.compile(r"\[ObservableProperty\] public partial ([\w?<>\[\]]+) (\w+) \{ get; (private )?set; \}(?: = ([^;\n]+);)?")


def expand(match):
	kind, name, access, value = match.groups()
	field = "_field" + name
	return " ".join((
		f"private {kind} {field} = {value or 'default!'};",
		f"partial void On{name}Changed({kind} value);",
		f"public {kind} {name} {{ get => {field}; {access or ''}set {{",
		f"if(!System.Collections.Generic.EqualityComparer<{kind}>.Default.Equals({field}, value)) {{",
		f"{field} = value; On{name}Changed(value); OnPropertyChanged(nameof({name}));",
		"} } }",
	))


def main():
	folder = sys.argv[1]
	os.makedirs(folder, exist_ok=True)
	for path in sys.argv[2:]:
		with open(path, encoding="utf-8-sig") as f:
			text, count = PROPERTY.subn(expand, f.read())
		assert count == text.count("partial void On") - len(re.findall(r"partial void On\w+Changed\([^)]*\)\s*\n\s*\{", text)), path
		with open(os.path.join(folder, os.path.basename(path)), "w", encoding="utf-8") as f:
			f.write("#nullable enable\n" + text)


if __name__ == "__main__":
	main()
