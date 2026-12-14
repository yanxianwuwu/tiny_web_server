#!/usr/bin/env python3
import os
print("Content-type: text/html")
print()
qs=os.environ.get("QUERY_STRING","")
print("<p>hello,")
if not qs:
    print("stranger!")
else:
    params= {}
    for pair in qs.split("&"):
        parts=pair.split("=")
        if len(parts)==2:
            params[parts[0]]=parts[1]
    name=params.get("name","stranger")
    age=params.get("age","unknown")
    print(f"{name}!you are {age}.")
print("</p>")

