# Python for SCO OpenServer 5

The current Python, complete, on OpenServer. Read the files your SCO programs write, turn them into spreadsheets, call web services, send mail, or replace a shell script that has grown too long.

This is Python 3.14.11 (package 3.14.11a), packaged by SCO Expert and tested on OpenServer 5.0.5, 5.0.6 and 5.0.7. HTTPS, SQLite, compression, threads and `pip` are all included.

**[Download Python 3.14.11](https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/latest)** · [More SCO OpenServer 5 binaries](https://scoexpert.com/guides/sco-openserver-5-binaries/)

## Before you start

You need about 80 MB of free disk space to install it, and about 45 MB afterwards. Install [our entropy package](https://github.com/scoexpert/entropyd-for-SCO-OpenServer-5) first: HTTPS and `pip` need good random numbers, and OpenServer has no source of its own.

On 5.0.5 and 5.0.6 you also need SCO's [OSS646C supplement](https://ftp.scoexpert.com/openserver5/oss646c/), which brings newer system libraries. 5.0.7 already has them. OpenServer 5.0.5 has no `gunzip` either, so install [our gzip](https://github.com/scoexpert/Gzip-1.13-for-SCO-OpenServer-5) there, or unpack the download on another machine. [The guide to 5.0.5](https://scoexpert.com/guides/openssh-sco-openserver-5-0-5/) has the full order.

An older Python can stay where it is. This one is called `python3.14`, and it only takes the name `python3` if nothing else has it.

## Install

Our 3.14.11 package is updated by the same commands. Modules you installed with `pip`, and your virtual environments, stay as they are.

As root, in an empty directory on the SCO machine, download the package with [our curl](https://github.com/scoexpert/curl-for-SCO-OpenServer-5):

```sh
/usr/local/bin/curl -LO https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/download/v3.14.11a/python-3.14.11a-vols.tar.gz
```

Or download it on another machine and copy it over. Then, in the same directory:

```sh
gunzip -c python-3.14.11a-vols.tar.gz | tar xf -
/etc/custom -i -z `pwd`/python-3.14.11a-vols -p Scoexpert:PYTHON314
/etc/custom -v strict -p Scoexpert:PYTHON314
/usr/local/bin/python3.14 --version
```

The second command says nothing for a minute or two on OpenServer 5.0.5 while it copies the files. Let it finish.

The third command should report 0 discrepancies, and the last one should show Python 3.14.11. If it doesn't, the reason is in `/var/adm/python-ccs.log`.

## Use it

Put `/usr/local/bin` on your path and start it. The arrow keys bring back earlier lines, and `exit` leaves:

```sh
PATH=/usr/local/bin:$PATH; export PATH
python3.14
```

### A SCO text file into Excel

Give the project a directory of its own, with the module that writes Excel files:

```sh
python3.14 -m venv /u/reports
/u/reports/bin/pip install openpyxl
cd /u/reports
```

Say one of your programs writes `orders.txt`, with a bar between the columns:

```
BOLT|500|0.12
HINGE|40|3.75
```

Save this as `orders.py`:

```python
import csv, openpyxl

book = openpyxl.Workbook()
sheet = book.active
with open("orders.txt", encoding="latin-1", newline="") as f:
    for part, qty, price in csv.reader(f, delimiter="|"):
        sheet.append([part, int(qty), float(price)])
sheet.append(["Total", None, f"=SUMPRODUCT(B1:B{sheet.max_row},C1:C{sheet.max_row})"])
book.save("orders.xlsx")
```

```sh
bin/python orders.py
```

`orders.xlsx` opens in Excel, with a total that Excel works out for itself.

### Ask a web service

```python
import json, urllib.request

with urllib.request.urlopen("https://api.github.com/repos/python/cpython") as reply:
    data = json.load(reply)
print(data["full_name"], data["description"])
```

### Fetch files from the SCO machine with a browser

In the directory you want to share, for as long as you need it:

```sh
python3.14 -m http.server 8000
```

Then open `http://your-sco-machine:8000`. Anyone on your network can read that directory until you stop it with Ctrl-C or Delete.

## What 3.14.11a corrects

Our first 3.14.11 package gave `math.sin`, `math.cos` and `math.tan` the wrong sign for about a quarter of the angles above 100 radians, in `cmath` and in Python's SQLite too. The fault is in OpenServer's own maths library, so this package brings its own versions of them, and of powers.

## Good to know

- **Modules:** `pip` can install anything written in Python itself, which is most of what's on [pypi.org](https://pypi.org). Modules that contain C code can't be built on OpenServer, because its compilers are too old. That rules out pandas and numpy.
- **Accented letters:** Python expects UTF-8. For files from an older SCO program, add `encoding="latin-1"` when you open them, as in the example above.
- **Dates** after 2038 are right in Python. The machine's own clock and the times of its files still stop there.
- **Files** can be up to 2 GB.
- **Short waits** are rounded up to the system's clock, about a twentieth of a second.
- **Not included:** windows on the screen (tkinter and IDLE), IPv6, and the `readline` and `dbm.gnu` modules.

## Earlier versions

Use 3.14 for anything new. An older version is only for a script that needs it: newer Pythons have dropped some old modules, `telnetlib` and `cgi` among them.

| Version | Choose it for |
| --- | --- |
| [3.10.13](https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/tag/v1.0.0) | A script that uses a module 3.14 no longer has. HTTPS, threads and `pip` |
| [3.7.17](https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/tag/v3.7.17) | A script written for 3.7 |
| [3.6.15](https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/tag/v3.6.15) | A script written for 3.6. No threads |
| [3.4.10](https://github.com/scoexpert/Python-for-SCO-OpenServer-5/releases/tag/v3.4.10) | A script written for 3.4. No threads |

These are plain archives, built on OpenServer 5.0.7. Each release has its own instructions, and each version has a directory of its own, so they can sit beside 3.14.

Scripts written for Python 2 need [Python 2.7](https://github.com/scoexpert/Python-2-for-SCO-OpenServer-5).

## Remove

```sh
/etc/custom -p Scoexpert:PYTHON314 -r
```

Modules you installed for everyone with `pip3.14` are left in `/usr/local/lib/python3.14/site-packages`.

## Tested

Python's own tests, about 44,000 of them, were run on all three versions. What still differs comes from OpenServer itself, such as its clock and its old C shell. The package was then installed, used as an ordinary user and removed on each version, and the examples on this page were run on all three.

## Source

The source is Python's own [Python-3.14.11.tar.xz](https://www.python.org/ftp/python/3.14.11/Python-3.14.11.tar.xz), with changes for OpenServer. The changes, the libraries inside it and how it was built are in [sco](sco).

## Licence

Python is under the [PSF licence](https://docs.python.org/3.14/license.html). OpenSSL, SQLite, ncurses, the threads library and the others it contains have their own. They are all in the package, in `/usr/local/share/doc/python`.
