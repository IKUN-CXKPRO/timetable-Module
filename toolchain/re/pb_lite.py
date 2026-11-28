"""极简 protobuf wire-format 解析器（无 schema，用于逆向未知 .db 值）。"""
from __future__ import annotations

WIRE_VARINT, WIRE_64, WIRE_LEN, WIRE_32 = 0, 1, 2, 5


def read_varint(buf: bytes, i: int) -> tuple[int, int]:
    shift = 0
    val = 0
    while True:
        if i >= len(buf):
            raise ValueError("varint 越界")
        b = buf[i]
        i += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, i
        shift += 7
        if shift > 63:
            raise ValueError("varint 过长")


def fields(buf: bytes) -> list[tuple[int, int, object]]:
    """返回 [(field_no, wire_type, value)]，value 为 int 或 bytes。"""
    out = []
    i = 0
    while i < len(buf):
        key, i = read_varint(buf, i)
        no, wire = key >> 3, key & 7
        if no == 0:
            raise ValueError(f"非法字段号 0 @ {i}")
        if wire == WIRE_VARINT:
            val, i = read_varint(buf, i)
        elif wire == WIRE_64:
            val, i = buf[i:i + 8], i + 8
        elif wire == WIRE_LEN:
            ln, i = read_varint(buf, i)
            val, i = buf[i:i + ln], i + ln
        elif wire == WIRE_32:
            val, i = buf[i:i + 4], i + 4
        else:
            raise ValueError(f"未知 wire type {wire}")
        out.append((no, wire, val))
    return out


def looks_like_message(buf: bytes) -> bool:
    """严格判定：必须完整消费全部字节、字段号合理、且至少一个非 LEN 字段。

    纯 ASCII 文本（如 'band Media'）也能被宽松解析成 protobuf，必须挡掉。
    """
    if len(buf) < 2:
        return False
    try:
        i = 0
        count = 0
        has_scalar = False
        while i < len(buf):
            key, i = read_varint(buf, i)
            no, wire = key >> 3, key & 7
            if not (1 <= no <= 4096):
                return False
            if wire == WIRE_VARINT:
                _, i = read_varint(buf, i)
                has_scalar = True
            elif wire == WIRE_64:
                if i + 8 > len(buf):
                    return False
                i += 8
                has_scalar = True
            elif wire == WIRE_LEN:
                ln, i = read_varint(buf, i)
                if ln > len(buf) - i:
                    return False
                i += ln
            elif wire == WIRE_32:
                if i + 4 > len(buf):
                    return False
                i += 4
                has_scalar = True
            else:
                return False
            count += 1
        return count > 0 and has_scalar
    except Exception:
        return False


def dump(buf: bytes, indent: int = 0, max_depth: int = 8) -> str:
    pad = "  " * indent
    lines = []
    try:
        fs = fields(buf)
    except Exception as exc:
        return f"{pad}<raw {len(buf)}B: {exc}>"
    for no, wire, val in fs:
        if wire == WIRE_VARINT:
            lines.append(f"{pad}{no}: varint {val}")
        elif wire in (WIRE_64, WIRE_32):
            lines.append(f"{pad}{no}: fixed {val.hex()}")
        else:
            if indent < max_depth and len(val) and looks_like_message(val):
                lines.append(f"{pad}{no}: msg({len(val)}B) {{")
                lines.append(dump(val, indent + 1, max_depth))
                lines.append(f"{pad}}}")
            else:
                try:
                    text = val.decode("utf-8")
                    printable = all(c.isprintable() or c in "\n\t" for c in text)
                except UnicodeDecodeError:
                    printable = False
                if printable and val and any(not c.isascii() or c.isalnum() for c in text):
                    lines.append(f"{pad}{no}: str({len(val)}B) {text!r}")
                else:
                    lines.append(f"{pad}{no}: bytes({len(val)}B) {val[:32].hex()}")
    return "\n".join(lines)


if __name__ == "__main__":
    import sys
    data = open(sys.argv[1], "rb").read()
    print(dump(data))
