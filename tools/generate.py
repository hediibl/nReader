#!/usr/bin/env python3

import hashlib
import json
import os
import re
import subprocess
import sys

DW_ATE_BOOLEAN = 0x02
DW_ATE_FLOAT = 0x04
DW_ATE_SIGNED = (0x05, 0x06)
DW_ATE_UNSIGNED = (0x07, 0x08)

QUALIFIERS = ("typedef", "const_type", "volatile_type", "atomic_type")


class Error(Exception):
    pass


class Die:
    def __init__(self, tag):
        self.tag = tag
        self.attributes = {}
        self.children = []


def parse_debug_info(text):
    dies = {}
    ancestors = []
    for line in text.splitlines():
        match = re.match(r"\s*<([0-9a-f]+)><([0-9a-f]+)>: Abbrev Number: \d+ \(DW_TAG_(\w+)\)", line)
        if match:
            depth, offset, tag = int(match[1], 16), int(match[2], 16), match[3]
            die = dies[offset] = Die(tag)
            del ancestors[depth:]
            if ancestors:
                ancestors[-1].children.append(die)
            ancestors.append(die)
            continue
        match = re.match(r"\s*<[0-9a-f]+>\s+DW_AT_(\w+)\s*: ?(.*)", line)
        if match and ancestors:
            value = re.sub(r"^\((?:indirect|indexed)[^)]*\): ", "", match[2])
            ancestors[-1].attributes[match[1]] = value.strip()
    return dies


class Types:
    def __init__(self, dies):
        self.dies = dies

    def type_of(self, die):
        while True:
            reference = die.attributes.get("type")
            if reference is None:
                raise Error("void is not supported")
            die = self.dies[int(reference.strip("<>"), 16)]
            if die.tag not in QUALIFIERS:
                return die

    def size_of(self, die):
        if die.tag == "array_type":
            size = self.size_of(self.type_of(die))
            for dimension in self.dimensions_of(die):
                size *= dimension
            return size
        return int(die.attributes["byte_size"], 0)

    def dimensions_of(self, die):
        dimensions = []
        for child in die.children:
            if child.tag != "subrange_type":
                continue
            if "count" in child.attributes:
                dimensions.append(int(child.attributes["count"], 0))
            elif "upper_bound" in child.attributes:
                dimensions.append(int(child.attributes["upper_bound"], 0) + 1)
            else:
                raise Error("arrays without a size are not supported")
        return dimensions


class Generator:
    def __init__(self, types):
        self.types = types
        self.lines = []
        self.depth = 1

    def emit(self, line):
        self.lines.append("    " * self.depth + line)

    def members(self, die, offset):
        members = [child for child in die.children if child.tag == "member"]
        if die.tag == "union_type":
            fields = [m for m in members if m.attributes.get("name") == "fields"]
            if fields:
                member_type = self.types.type_of(fields[0])
                if member_type.tag not in ("structure_type", "union_type"):
                    raise Error("fields: must be a struct or a union")
                yield from self.members(member_type, offset)
                return
        for member in members:
            name = member.attributes.get("name")
            if name is not None and name.startswith("_"):
                continue
            if "bit_size" in member.attributes:
                raise Error(f"{name}: bit-fields are not supported")
            member_type = self.types.type_of(member)
            member_offset = offset + int(member.attributes.get("data_member_location", "0"), 0)
            if name is None:
                yield from self.members(member_type, member_offset)
            else:
                yield name, member_type, member_offset

    def is_list(self, die):
        if die.tag != "array_type":
            return False
        element = self.types.type_of(die)
        if len(self.types.dimensions_of(die)) > 1 or element.tag != "base_type":
            return True
        return element.attributes["name"] != "char" and int(element.attributes["encoding"].split()[0], 0) not in DW_ATE_UNSIGNED

    def counted_members(self, die, offset):
        members = list(self.members(die, offset))
        lists = {name for name, member_type, _ in members if self.is_list(member_type)}
        counts = {}
        for name, member_type, member_offset in members:
            if not name.endswith("_count") or name.removesuffix("_count") not in lists:
                continue
            if member_type.tag != "base_type" or self.types.size_of(member_type) != 4 or int(member_type.attributes["encoding"].split()[0], 0) not in DW_ATE_UNSIGNED:
                raise Error(f"{name}: the length of a list must be a u32")
            counts[name.removesuffix("_count")] = member_offset
        for name, member_type, member_offset in members:
            if not name.endswith("_count") or name.removesuffix("_count") not in counts:
                yield name, member_type, member_offset, counts.get(name)

    def object_members(self, die, address, offset=0):
        for name, member_type, member_offset, count_offset in self.counted_members(die, offset):
            count = None if count_offset is None else f"*(const u32 *)({address} + {count_offset})"
            try:
                self.value(f'"{name}"', member_type, f"{address} + {member_offset}", count)
            except Error as error:
                raise Error(f"{name}: {error}") from None

    def value(self, key, die, address, count=None):
        if die.tag == "array_type":
            self.array(key, self.types.type_of(die), self.types.dimensions_of(die), address, count)
        elif die.tag in ("structure_type", "union_type"):
            self.emit(f"json_begin_object(json, {key});")
            self.object_members(die, address)
            self.emit("json_end_object(json);")
        elif die.tag == "base_type":
            self.scalar(key, die, address)
        else:
            raise Error(f"{die.tag} is not supported")

    def array(self, key, element, dimensions, address, count=None):
        if len(dimensions) == 1 and element.tag == "base_type":
            size = self.types.size_of(element) * dimensions[0]
            if element.attributes["name"] == "char":
                self.emit(f"json_string(json, {key}, {address}, {size});")
                return
            if int(element.attributes["encoding"].split()[0], 0) in DW_ATE_UNSIGNED:
                self.emit(f"json_hex(json, {key}, {address}, {size});")
                return
        stride = self.types.size_of(element)
        for dimension in dimensions[1:]:
            stride *= dimension
        index = f"i{self.depth}"
        limit = "" if count is None else f" && {index} < {count}"
        self.emit(f"json_begin_array(json, {key});")
        self.emit(f"for (u32 {index} = 0; {index} < {dimensions[0]}{limit}; {index}++) {{")
        self.depth += 1
        element_address = f"{address} + {index} * {stride}"
        if len(dimensions) > 1:
            self.array("NULL", element, dimensions[1:], element_address)
        else:
            self.value("NULL", element, element_address)
        self.depth -= 1
        self.emit("}")
        self.emit("json_end_array(json);")

    def scalar(self, key, die, address):
        name = die.attributes["name"]
        size = self.types.size_of(die)
        encoding = int(die.attributes["encoding"].split()[0], 0)
        if name == "char":
            self.emit(f"json_string(json, {key}, {address}, {size});")
        elif encoding in DW_ATE_UNSIGNED:
            self.emit(f"json_hex(json, {key}, {address}, {size});")
        elif encoding in DW_ATE_SIGNED:
            self.emit(f"json_signed(json, {key}, {address}, {size});")
        elif encoding == DW_ATE_BOOLEAN:
            self.emit(f"json_bool(json, {key}, {address});")
        elif encoding == DW_ATE_FLOAT and size in (4, 8):
            self.emit(f"json_float(json, {key}, {address}, {size});")
        else:
            raise Error(f"{name} is not supported")


class SchemaBuilder:
    def __init__(self, types):
        self.types = types
        self.members = Generator(types).counted_members

    def fields(self, die):
        fields = {}
        for name, member_type, _, _ in self.members(die, 0):
            try:
                fields[name] = self.node(member_type)
            except Error as error:
                raise Error(f"{name}: {error}") from None
        return fields

    def node(self, die):
        if die.tag == "array_type":
            return self.array(self.types.type_of(die), self.types.dimensions_of(die))
        if die.tag in ("structure_type", "union_type"):
            return {"type": "object", "fields": self.fields(die)}
        return {"type": self.kind(die), "size": self.types.size_of(die)}

    def array(self, element, dimensions):
        if len(dimensions) == 1 and element.tag == "base_type":
            kind = self.kind(element)
            if kind in ("string", "hex"):
                return {"type": kind, "size": self.types.size_of(element) * dimensions[0]}
        item = self.array(element, dimensions[1:]) if len(dimensions) > 1 else self.node(element)
        return {"type": "list", "count": dimensions[0], "element": item}

    def kind(self, die):
        if die.tag != "base_type":
            raise Error(f"{die.tag} is not supported")
        encoding = int(die.attributes["encoding"].split()[0], 0)
        if die.attributes["name"] == "char":
            return "string"
        if encoding in DW_ATE_UNSIGNED:
            return "hex"
        if encoding in DW_ATE_SIGNED:
            return "signed"
        if encoding == DW_ATE_BOOLEAN:
            return "bool"
        if encoding == DW_ATE_FLOAT:
            return "float"
        raise Error(f"{die.attributes['name']} is not supported")


def symbol(path):
    return "reading_" + re.sub(r"\W", lambda match: f"_{ord(match[0]):02x}_", path)


def returns_code(dies):
    die = next(
        die for die in dies.values()
        if die.tag == "variable" and die.attributes.get("name") == "probe_read"
    )
    while die.tag != "subroutine_type":
        die = dies[int(die.attributes["type"].strip("<>"), 16)]
    return "type" in die.attributes


def load_struct(path, probe, readelf):
    dump = subprocess.run(
        [readelf, "--debug-dump=info", probe],
        check=True, capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"},
    ).stdout
    dies = parse_debug_info(dump)
    variable = next(
        die for die in dies.values()
        if die.tag == "variable" and die.attributes.get("name") == "probe_data"
    )
    types = Types(dies)
    data = types.type_of(variable)
    if data.tag not in ("structure_type", "union_type"):
        raise Error(f"{path.split('/')[-1]}_t must be a struct or a union")
    return types, data, returns_code(dies)


def generate_reading(path, probe, readelf):
    name = path.split("/")[-1]
    types, data, has_code = load_struct(path, probe, readelf)
    generator = Generator(types)
    generator.object_members(data, "data")
    body = "\n".join(generator.lines)
    call = f"return {name}_read(&reading);" if has_code else f"{name}_read(&reading);\n    return 0;"
    return f"""\
#include "{path}.h"

#include "readings.h"
#include "utils/json.h"

static {name}_t reading __attribute__((aligned(32)));

static s32 extract(void) {{
    {call}
}}

static void transform(json_t *json) {{
    const u8 *data = (const u8 *)&reading;
    (void)data;
{body}
}}

const reading_t {symbol(path)} = {{"{path}", extract, transform}};
"""


def generate_schema(probes, readelf, paths):
    readings = {}
    for path in paths:
        types, data, _ = load_struct(path, f"{probes}/{path}.o", readelf)
        readings[path] = SchemaBuilder(types).fields(data)
    return json.dumps({"readings": readings}, indent=4) + "\n"


def generate_index(paths):
    tree = {}
    for path in paths:
        *folders, name = path.split("/")
        node = tree
        for folder in folders:
            node = node.setdefault(folder, {})
            if isinstance(node, str):
                raise Error(f"{path}.c: error: {node}.c and the folder {node}/ would share the same JSON key")
        if name in node:
            raise Error(f"{path}.c: error: {path}.c and the folder {path}/ would share the same JSON key")
        node[name] = path

    lines = []

    def emit(node):
        for key, child in node.items():
            lines.append(f'    json_begin_object(json, "{key}");')
            if isinstance(child, str):
                lines.append(f"    {symbol(child)}.transform(json);")
            else:
                emit(child)
            lines.append("    json_end_object(json);")

    emit(tree)
    externs = "".join(f"extern const reading_t {symbol(path)};\n" for path in paths)
    entries = "".join(f"    &{symbol(path)},\n" for path in paths)
    body = "\n".join(lines)
    return f"""\
#include "readings.h"

{externs}
const reading_t *const readings[] = {{
{entries}    NULL
}};

void readings_transform(json_t *json) {{
{body}
}}
"""


def generate_hash(schema):
    with open(schema, "rb") as file:
        digest = hashlib.sha1(file.read()).digest()
    values = ", ".join(f"0x{byte:02x}" for byte in digest)
    return f"#define SCHEMA_HASH {{{values}}}\n"


def write_if_changed(path, content):
    try:
        with open(path, encoding="utf-8") as file:
            if file.read() == content:
                return
    except FileNotFoundError:
        pass
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(content)


def main():
    command, *arguments = sys.argv[1:]
    if command == "reading":
        path, probe, readelf, output = arguments
        try:
            content = generate_reading(path, probe, readelf)
        except Error as error:
            sys.exit(f"source/{path}.h: error: {error}")
        with open(output, "w", encoding="utf-8", newline="\n") as file:
            file.write(content)
    elif command == "index":
        output, *paths = arguments
        try:
            content = generate_index(paths)
        except Error as error:
            sys.exit(f"source/{error}")
        write_if_changed(output, content)
    elif command == "schema":
        output, probes, readelf, *paths = arguments
        write_if_changed(output, generate_schema(probes, readelf, paths))
    elif command == "hash":
        output, schema = arguments
        write_if_changed(output, generate_hash(schema))


if __name__ == "__main__":
    main()
