import sys
import xml.etree.ElementTree as xml

for test in xml.parse(sys.argv[1]).getroot().iter("testcase"):
    if test.get("status") != "fail":
        continue
    lines = (test.findtext("system-out") or "").strip().splitlines()
    chosen = [line for line in lines if "FALLO" in line][:25] + ["..."] + lines[-12:]
    message = "\n".join([f"{test.get('time')} s", *chosen])[:3800]
    print(f"::error title={test.get('name')}::" + message.replace("%", "%25").replace("\r", "").replace("\n", "%0A"))
