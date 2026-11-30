# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Minimal reader for flattened Haiku BMessages (native 'HMF1', BeOS R5 '1BOF' and Dano '2BOF').

Layout follows headers/private/app/MessagePrivate.h and
BMessage::Unflatten()/FindData() in src/kits/app/Message.cpp:

    message_header (little endian, packed):
        uint32 format ('HMF1' as bytes), uint32 what, uint32 flags,
        int32 target, int32 current_specifier, int32 message_area,
        int32 reply_port, int32 reply_target, int32 reply_team,
        uint32 data_size, uint32 field_count, uint32 hash_table_size,
        int32 hash_table[5]
    field_header[field_count]:
        uint16 flags, uint16 name_length, uint32 type, uint32 count,
        uint32 data_size, uint32 offset, int32 next_field
    data[data_size]:
        per field at `offset`: name (name_length bytes, NUL terminated),
        then either `count` fixed-size items (FIELD_FLAG_FIXED_SIZE) or
        `count` items each prefixed with a uint32 byte length.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

FIELD_FLAG_VALID = 0x0001
FIELD_FLAG_FIXED_SIZE = 0x0002

_HEADER = struct.Struct("<4sIIiiiiiiIII5i")
_FIELD = struct.Struct("<HHIIIIi")


def type_code(code: str) -> int:
    """Convert a four-character type code such as 'MSGG' to its uint32 value."""
    return struct.unpack(">I", code.encode("ascii"))[0]


B_MESSAGE_TYPE = type_code("MSGG")
B_POINT_TYPE = type_code("BPNT")
B_BOOL_TYPE = type_code("BOOL")
B_INT32_TYPE = type_code("LONG")
B_INT8_TYPE = type_code("BYTE")
B_INT16_TYPE = type_code("SHRT")
B_INT64_TYPE = type_code("LLNG")
B_FLOAT_TYPE = type_code("FLOT")
B_DOUBLE_TYPE = type_code("DBLE")
B_STRING_TYPE = type_code("CSTR")


class MessageFormatError(ValueError):
    pass


@dataclass
class Message:
    what: int
    fields: dict[str, tuple[int, list]] = field(default_factory=dict)

    def what_str(self) -> str:
        raw = struct.pack(">I", self.what)
        return raw.decode("latin-1") if all(32 <= b < 127 for b in raw) else hex(self.what)

    def all(self, name: str, expected_type: int | None = None) -> list:
        entry = self.fields.get(name)
        if entry is None:
            return []
        ftype, values = entry
        if expected_type is not None and ftype != expected_type:
            return []
        return values

    def get(self, name: str, expected_type: int | None = None, default=None, index: int = 0):
        values = self.all(name, expected_type)
        return values[index] if index < len(values) else default


def _decode_item(ftype: int, raw: bytes):
    if ftype == B_MESSAGE_TYPE:
        return unflatten(raw)
    if ftype == B_POINT_TYPE:
        return struct.unpack("<ff", raw)
    if ftype == B_BOOL_TYPE:
        return raw[0] != 0
    if ftype == B_INT32_TYPE:
        return struct.unpack("<i", raw)[0]
    if ftype == B_INT8_TYPE:
        return struct.unpack("<b", raw)[0]
    if ftype == B_INT16_TYPE:
        return struct.unpack("<h", raw)[0]
    if ftype == B_INT64_TYPE:
        return struct.unpack("<q", raw)[0]
    if ftype == B_FLOAT_TYPE:
        return struct.unpack("<f", raw)[0]
    if ftype == B_DOUBLE_TYPE:
        if len(raw) % 8 != 0:
            raise MessageFormatError(f"double data of size {len(raw)}")
        values = struct.unpack(f"<{len(raw) // 8}d", raw)
        return values[0] if len(values) == 1 else list(values)
    if ftype == B_STRING_TYPE:
        return raw.rstrip(b"\0").decode("utf-8", "replace")
    return raw


def _pad_to_8(value: int) -> int:
    return (value + 7) & ~7


def _unflatten_r5(buffer: bytes) -> tuple[Message, int]:
    """BeOS R5 format ('1BOF' little endian), per MessageAdapter::_UnflattenR5Message."""
    _magic, _checksum, _size, what, msg_flags = struct.unpack_from("<IIiiB", buffer, 0)
    pos = 17
    if msg_flags & 0x02:  # R5_MESSAGE_FLAG_INCLUDE_TARGET
        pos += 4
    if msg_flags & 0x04:  # R5_MESSAGE_FLAG_INCLUDE_REPLY: 3 x int32 + 4 flag bytes
        pos += 12 + 4
    message = Message(what=what)
    flags = buffer[pos]; pos += 1
    while flags & 0x01:  # R5_FIELD_FLAG_VALID
        fixed = bool(flags & 0x04)
        mini = bool(flags & 0x02)
        single = bool(flags & 0x08)
        (ftype,) = struct.unpack_from("<I", buffer, pos); pos += 4
        if single:
            count = 1
        elif mini:
            count = buffer[pos]; pos += 1
        else:
            (count,) = struct.unpack_from("<i", buffer, pos); pos += 4
        if mini:
            data_size = buffer[pos]; pos += 1
        else:
            (data_size,) = struct.unpack_from("<i", buffer, pos); pos += 4
        if data_size <= 0:
            raise MessageFormatError("R5 field with non-positive data size")
        name_length = buffer[pos]; pos += 1
        name = buffer[pos:pos + name_length].decode("utf-8", "replace"); pos += name_length
        data = buffer[pos:pos + data_size]; pos += data_size
        values = []
        p = 0
        item_size = data_size // count if fixed else 0
        for _ in range(count):
            if not fixed:
                (item_size,) = struct.unpack_from("<i", data, p); p += 4
            values.append(_decode_item(ftype, data[p:p + item_size]))
            p += item_size if fixed else _pad_to_8(item_size + 4) - 4
        message.fields[name] = (ftype, values)
        flags = buffer[pos]; pos += 1
    return message, pos


_FIXED_TYPES_DANO = {type_code(t) for t in
                     ("RECT", "BPNT", "BYTE", "SHRT", "LONG", "LLNG", "BOOL", "FLOT", "DBLE", "PNTR", "MSNG")}


def _unflatten_dano(buffer: bytes) -> tuple[Message, int]:
    """BeOS Dano format ('2BOF' little endian), per MessageAdapter::_UnflattenDanoMessage."""
    (size,) = struct.unpack_from("<i", buffer, 4)
    what, _padding = struct.unpack_from("<ii", buffer, 8)
    message = Message(what=what)
    # The reader subtracts the leading section header (format + size) and the
    # message header from `size`; sections therefore span [16, 16 + size - 16).
    body = size - 16
    pos = 16
    offset = 0
    while offset < body:
        code, section_size = struct.unpack_from("<Ii", buffer, pos)
        section_size = _pad_to_8(section_size)
        if section_size < 0 or offset + section_size > body:
            raise MessageFormatError("bad Dano section size")
        data = buffer[pos + 8:pos + section_size]
        if code == type_code("SGDa"):
            ftype, item_size, name_length = struct.unpack_from("<IiB", data, 0)
            name = data[9:9 + name_length].decode("utf-8", "replace")
            data_offset = _pad_to_8(9 + name_length + 1)
            item = _decode_item(ftype, data[data_offset:data_offset + item_size])
            message.fields.setdefault(name, (ftype, []))[1].append(item)
        elif code == type_code("FADa"):
            ftype, per_item, name_length = struct.unpack_from("<IiB", data, 0)
            name = data[9:9 + name_length].decode("utf-8", "replace")
            data_offset = _pad_to_8(9 + name_length + 1)
            (count,) = struct.unpack_from("<i", data, data_offset)
            data_offset += 8
            values = message.fields.setdefault(name, (ftype, []))[1]
            for k in range(count):
                values.append(_decode_item(ftype, data[data_offset + k * per_item:data_offset + (k + 1) * per_item]))
        elif code == type_code("VADa"):
            ftype, _pad, name_length = struct.unpack_from("<IiB", data, 0)
            name = data[9:9 + name_length].decode("utf-8", "replace")
            data_offset = _pad_to_8(9 + name_length + 1)
            (count,) = struct.unpack_from("<i", data, data_offset)
            data_offset += 4
            (total,) = struct.unpack_from("<i", data, data_offset)  # ssize_t on 32-bit BeOS
            data_offset += 4
            end_points = struct.unpack_from(f"<{count}i", data, data_offset + total)
            values = message.fields.setdefault(name, (ftype, []))[1]
            for k in range(count):
                item_offset = _pad_to_8(end_points[k - 1]) if k > 0 else 0
                values.append(_decode_item(ftype, data[data_offset + item_offset:data_offset + end_points[k]]))
        offset += section_size
        pos += section_size
    return message, size


def unflatten(buffer: bytes) -> Message:
    if buffer[:4] == b"1BOF":
        return _unflatten_r5(buffer)[0]
    if buffer[:4] == b"2BOF":
        return _unflatten_dano(buffer)[0]
    if len(buffer) < _HEADER.size:
        raise MessageFormatError("buffer shorter than message header")
    header = _HEADER.unpack_from(buffer, 0)
    fmt, what, _flags = header[0], header[1], header[2]
    if fmt != b"HMF1":
        raise MessageFormatError(f"unsupported message format {fmt!r}")
    data_size, field_count = header[9], header[10]

    fields_start = _HEADER.size
    data_start = fields_start + field_count * _FIELD.size
    data_end = data_start + data_size
    if data_end > len(buffer):
        raise MessageFormatError("message data exceeds buffer")
    data = buffer[data_start:data_end]

    message = Message(what=what)
    for i in range(field_count):
        flags, name_length, ftype, count, fsize, offset, _next = _FIELD.unpack_from(
            buffer, fields_start + i * _FIELD.size)
        if not flags & FIELD_FLAG_VALID:
            continue
        name = data[offset:offset + name_length].rstrip(b"\0").decode("utf-8", "replace")
        pos = offset + name_length
        values = []
        if flags & FIELD_FLAG_FIXED_SIZE:
            item_size = fsize // count if count else 0
            for k in range(count):
                values.append(_decode_item(ftype, data[pos + k * item_size:pos + (k + 1) * item_size]))
        else:
            for _ in range(count):
                (size,) = struct.unpack_from("<I", data, pos)
                pos += 4
                values.append(_decode_item(ftype, data[pos:pos + size]))
                pos += size
        message.fields[name] = (ftype, values)
    return message


def message_size(buffer: bytes) -> int:
    """Total byte length of the flattened message at the start of `buffer`."""
    if buffer[:4] == b"1BOF":
        return _unflatten_r5(buffer)[1]
    if buffer[:4] == b"2BOF":
        return _unflatten_dano(buffer)[1]
    header = _HEADER.unpack_from(buffer, 0)
    return _HEADER.size + header[10] * _FIELD.size + header[9]
