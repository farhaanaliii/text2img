import struct
import sys
import zlib

for path in sys.argv[1:]:
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path

    pos = 8
    idat = b""
    width = height = color_type = None

    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]

        if ctype == b"IHDR":
            width, height = struct.unpack(">II", chunk[:8])
            color_type = chunk[9]

        if ctype == b"IDAT":
            idat += chunk

        pos += 12 + length

    raw = zlib.decompress(idat)
    channels = 3 if color_type == 2 else 1

    assert len(raw) == height * (width * channels + 1), (path, len(raw), width, height, channels)

    print(f"{path}: {width}x{height} color_type={color_type} ok")
