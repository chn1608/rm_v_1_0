import io
import json

HERE = "C:/Users/33515/Desktop/rm_v_1_0/chen_bot_v_1_0/Firmware/HMI/"


def escape(value):
    out = []
    for byte in value.encode("utf-8"):
        ch = chr(byte)
        if 32 <= byte < 127 and ch not in ('"', "\\"):
            out.append(ch)
        else:
            out.append("\\%03o" % byte)
    return '"' + "".join(out) + '"'


text_path = HERE + "text.json"
strings = json.loads(io.open(text_path, encoding="utf-8").read())
strings["K1_MV"] = "K1\u7535\u538b"
strings["K2_MV"] = "K2\u7535\u538b"
strings["WATCHDOG"] = "WDG"
strings["RESET_CAUSE"] = "RST"
io.open(text_path, "w", encoding="utf-8", newline="\n").write(
    json.dumps(strings, ensure_ascii=False, indent=2) + "\n")

header_path = HERE + "hmi_text.h"
source = io.open(header_path, encoding="utf-8").read()
if "T_K1_MV" not in source:
    extra = "".join("#define T_%s %s\n" % (key, escape(strings[key]))
                    for key in ("K1_MV", "K2_MV", "WATCHDOG", "RESET_CAUSE"))
    source = source.rstrip("\n") + "\n" + extra
io.open(header_path, "w", encoding="ascii", newline="\n").write(source)
print("ok", len(strings))
