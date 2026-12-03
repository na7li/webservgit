# Changes made to Part B (`Response.cpp` and `Cgi.cpp`)

This file is for Part B. It lists **every change** made to your code after your push of 27 Nov (commit `8df40e5`). For each change it gives:

- what was wrong,
- why it was wrong,
- what the code is now,
- how it works,
- how to check it yourself.

The changed files are `src/Response.cpp` and `src/Cgi.cpp`, plus two lines in the `Makefile`. Your headers (`Response.hpp`, `Cgi.hpp`) did not change. Your design did not change either. Each fix is small and local.

To see the exact diff yourself:

```
git diff 8df40e5 HEAD -- src/Response.cpp src/Cgi.cpp Makefile
```

Every "check" command below was run on the current `main` and gave the result shown.

---

## Summary

| # | Where | What changed | Why, in one line |
|---|---|---|---|
| M1 | `Makefile:18-19` | added `Response.cpp` and `Cgi.cpp` to `SRC` | `make` failed with `undefined reference` |
| B1 | `Response.cpp:177` `checkPath()` | `decode()` no longer decodes `%XX` | Part A already decodes; decoding twice breaks names with `%` |
| B2 | `Cgi.cpp:50` `closeInheritedFds()` | `fcntl(F_SETFD, FD_CLOEXEC)` removed | `F_SETFD` is not allowed by the subject |
| B3 | `Cgi.cpp:38` `pathFromDirectory()` | a relative interpreter path is fixed after `chdir` | `execve("tests/cgi_tester")` failed inside the script folder → 502 |
| B4 | `Cgi.cpp:117` | `PATH_INFO` = the request path when nothing follows the script | the 42 `cgi_tester` needs `PATH_INFO` |
| B5 | `Cgi.cpp:18` `maxOutput` | output limit 16 MB → 512 MB | the 42 tester sends 100 MB through the CGI → it got 504 |
| B6 | `Response.cpp:287` `checkScript()` | a missing script file no longer gives 404 | the 42 tester expects any `.bla` URL to run the CGI |
| B7 | `Response.cpp:499` | folder with `index` set but the file missing → 404 (was 403) | 42 tester and NGINX behaviour |
| B8 | `Response.cpp:209-214` | check 405 **before** 501 | `HEAD /` must give 405, not 501 |
| B9 | `Response.cpp:215` | body limit: the location's `client_max_body_size` first | the 42 tester sets a limit of 100 on one location only |
| B10 | `Response.cpp:352` `freeName()` | a 2nd upload with the same name gets `name_1.ext` | the 2nd upload got 409 |

---

## 0 · How Part A calls your code now

You need this to follow the changes.

### What `HttpRequest` gives you

| Field | What is in it |
|---|---|
| `_method` | The method word. Known HTTP methods (`GET`, `POST`, `DELETE`, `HEAD`, `PUT`, `PATCH`, `OPTIONS`, `CONNECT`, `TRACE`) reach you. Unknown words like `FOO` are refused by the parser with 501 before you are called. |
| `_path` | **Already `%XX`-decoded** and cleaned: `/a/../b` → `/b`. A `..` that goes above `/` is refused with 400 by the parser. See B1. |
| `_query` | The text after `?`, raw, not decoded. |
| `_headers` | Map with **lowercase** names (`content-type`, `host`…). |
| `_body` | Already un-chunked when the request was `Transfer-Encoding: chunked`. |
| body limit | Already checked by the parser as soon as the headers arrive, with the location's limit (`HttpRequest::bodyLimitFor`, `HttpRequest.cpp:430`). Your check in `route()` stays as a second safety. |

### Who calls what (`src/Connection.cpp`, `src/Server.cpp`)

1. **Request complete.** `Connection::receive()` → `prepareResponse()` (`Connection.cpp:95`):
   - `matchServer()` picks the server block.
   - `Response::cgiTarget()` true → `startCgi()` → `new Cgi` + `Cgi::start()`.
   - Otherwise → `Response::build()`.
   - Any `int` you throw is caught. `405` goes back through `Response::build()`; any other code goes to `Response::error(code, server)`.
2. **While a CGI runs.**
   - `Server::eventsFor()` returns `0` for that client: no read, no write.
   - The 30 s idle rule is off for it: `isIdle()` returns false while `_cgi != NULL`.
3. **Every loop turn.**
   - `Server::checkCgis()` → `Connection::checkCgi()` → your `Cgi::finish()`.
   - When it returns true: `stopCgi()` (`delete _cgi`), then the answer is sent.
   - When it throws (`502`, `504`): `stopCgi()`, then `Response::error(code)`.
4. **End of every turn.** `Cgi::reap()` collects killed children that were not dead yet.
5. **`poll()` timeout.** It is 100 ms, so the loop wakes up to check the running CGIs even when no client does anything.
6. **Client leaves during a CGI.**
   - `~Connection()` does `delete _cgi`.
   - Your `~Cgi()` kills the child and removes the temp files.

---

## M1 · Makefile: your files were not compiled

**Problem.** On your push, `make` failed:

```
undefined reference to `Response::build(...)'
undefined reference to `Cgi::start(...)'
```

**Why.** `Response.cpp` and `Cgi.cpp` were in `src/` but not in the `SRC` list of the `Makefile`, so they were never compiled.

**Now** (`Makefile:18-19`):

```make
          $(SRCDIR)/Response.cpp \
          $(SRCDIR)/Cgi.cpp
```

---

## B1 · `decode()` → `checkPath()`: no double decoding

**Before** (`route()` and `upload()` called `decode(r._path)`):

```cpp
if (c == '%')
{
    if (i + 2 >= path.size() || hex(path[i + 1]) < 0 || hex(path[i + 2]) < 0)
        throw 400;
    c = hex(path[i + 1]) * 16 + hex(path[i + 2]);
    i += 2;
}
```

**Problem.** A file named `100%.txt` is requested as `/files/100%25.txt`.

1. Part A's parser decodes `%25` → `%`, so `_path` = `/files/100%.txt`.
2. Then your `decode()` saw `%.t`, which is not valid hex, so it threw **400**.

Every file name with a `%` was broken.

**Why.** The decoding was done twice. Part A's `HttpRequest::parseTarget()` (`HttpRequest.cpp:269`) already decodes `%XX` and cleans the path. Decoding a second time is wrong in general: `/%2541` asks for a file literally named `%41`, but two decodes turn it into `A`. The rule is to decode once, in one place.

**Now** (`Response.cpp:177`): the function is renamed `checkPath()`. It does not decode anymore. It only refuses:

- control characters (`< 32`, `127`) and `\` → 400,
- `..` → 403. This part is unchanged from your version.

`hex()` was removed because nothing used it any more. With `-Werror`, an unused `static` function fails the build.

**Check:**

```
$ printf x > "www/files/100%.txt" && ./webserv &
$ curl -s -o /dev/null -w '%{http_code}\n' 'http://localhost:8080/files/100%25.txt'
200
$ curl -s -o /dev/null -w '%{http_code}\n' 'http://localhost:8080/files/%2e%2e/%2e%2e/Makefile'
400
```

---

## B2 · No more `F_SETFD`: `closeInheritedFds()`

**Before** (in `temporary()` and in `start()`):

```cpp
if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0)
    throw 500;
```

**Problem.** The subject allows `fcntl()` only with `F_SETFL`, `O_NONBLOCK` and `FD_CLOEXEC`: "Any other flag is forbidden." `F_SETFD` is not in that list, and an evaluator can fail the project for it.

**Why the call was there.** It was a good reason: the child must not keep webserv's fds open. That means the listen sockets, the other clients' sockets and the other CGIs' temp files. Otherwise:

- a client socket stays open inside the script, so the client does not see the connection close;
- the child holds fds it should never touch.

**Now.** Both `fcntl` calls are removed. The child closes everything itself, after `dup2` and before `execve` (`Cgi.cpp:50`, called at `:156`):

```cpp
static void closeInheritedFds()
{
    for (int fd = 3; fd < 1024; ++fd)
        close(fd);
}
```

```cpp
if (_pid == 0)
{
    if (dup2(input, 0) < 0 || dup2(output, 1) < 0 || chdir(directory.c_str()) < 0)
        std::exit(126);
    closeInheritedFds();
    execve(program.c_str(), args, &values[0]);
    std::exit(127);
}
```

**How it works.**

- fds 0 and 1 are already the in and out files after `dup2`. fd 2 is stderr.
- Everything from 3 up is closed, including the original `input` and `output`, which `dup2` copied. So the `close(input); close(output);` lines you had in the child are covered too.
- `close()` on an fd that is not open just fails with no harm.
- It runs only in the child, so the parent's fds are not touched.

---

## B3 · `pathFromDirectory()`: relative interpreter after `chdir`

**Problem.** The 42 tester config (`config/tester.conf`) has:

```
cgi .bla tests/cgi_tester;
```

`GET /directory/youpi.bla` gave **502**.

**Why.** The child does `chdir("tests/YoupiBanane")` (correct: the subject says the CGI must run in the script's folder), then `execve("tests/cgi_tester")`. That relative path is resolved from the **new** folder, so it does not exist. `execve` fails, the child exits with 127, and `finish()` gives 502.

**Now** (`Cgi.cpp:38`, used at `:145`):

```cpp
static std::string pathFromDirectory(const std::string &path, const std::string &directory)
{
    if (path.empty() || path[0] == '/' || directory.empty() || directory[0] == '/')
        return path;
    std::string back;
    std::istringstream parts(directory);
    std::string part;
    while (std::getline(parts, part, '/'))
        if (!part.empty() && part != ".")
            back += "../";
    return back + path;
}
```

**How it works.**

| Case | Result |
|---|---|
| directory `tests/YoupiBanane` (2 parts) | `tests/cgi_tester` → `../../tests/cgi_tester`, which is correct from inside that folder |
| absolute interpreter, like `/usr/bin/python3` | returned unchanged |
| absolute directory | returned unchanged, because then `script` was already absolute and nothing is relative to fix |

`getcwd()` and `realpath()` would be simpler but they are not in the subject's list of allowed functions.

The same `program` string is used for `argv[0]` and for `execve`.

**Check:**

```
$ ./webserv config/tester.conf &
$ curl -s -o /dev/null -w '%{http_code}\n' http://localhost:8090/directory/youpi.bla
200
```

---

## B4 · `PATH_INFO` when nothing follows the script name

**Before:**

```cpp
env.push_back("PATH_INFO=" + r._path.substr(scriptEnd));
```

**Problem.** For `/directory/youpi.bla` nothing follows the script name, so `PATH_INFO` was empty. The 42 `cgi_tester` then answers `Status: 500` with the text "PATH_INFO not found".

**Now** (`Cgi.cpp:116-117`):

```cpp
std::string pathInfo = r._path.substr(scriptEnd);
env.push_back("PATH_INFO=" + (pathInfo.empty() ? r._path : pathInfo));
```

**How it works.**

| Request | `PATH_INFO` |
|---|---|
| `/cgi-bin/hello.py/extra/part` | `/extra/part` (same as before) |
| `/cgi-bin/hello.py` | `/cgi-bin/hello.py` (the full path; was empty) |

This is what the 42 tester expects. `hello.py` does not read `PATH_INFO`, so it is not affected.

---

## B5 · Output limit 16 MB → 512 MB (`maxOutput`)

**Before** (two places in `finish()`):

```cpp
st.st_size > 16 * 1024 * 1024
```

**Problem.** The 42 tester does `POST /directory/youpi.bla` with a body of **100,000,000 bytes**. `cgi_tester` sends back as much as it receives, so its output passed 16 MB, `finish()` killed it, and the answer was **504**.

**Now** (`Cgi.cpp:18`, used at `:180` and `:193`):

```cpp
static const off_t maxOutput = static_cast<off_t>(512) * 1024 * 1024;
```

**How it works.** This is the same logic as before with a bigger limit, now in one named constant instead of a number written twice. It still protects the server from a script that prints forever, because 5 s or 512 MB, whichever comes first, gives 504. `static_cast<off_t>` makes the multiplication run in `off_t` and not `int`.

**Check** (30 MB, more than the old limit):

```
$ head -c 30000000 /dev/zero > big.bin
$ curl -s -o /dev/null -w '%{http_code} %{size_download}\n' -X POST \
       -H 'Content-Type: test/file' --data-binary @big.bin http://localhost:8090/directory/youpi.bla
200 30000000
```

---

## B6 · A missing script file no longer stops the CGI: `checkScript()`

**Before** (end of `cgiTarget()`):

```cpp
if (!exists(script, s))
    throw 404;
if (!S_ISREG(s.st_mode) || access(script.c_str(), R_OK) != 0)
    throw 403;
safeParents(script);
int fd = open(script.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
if (fd < 0)
    throw 403;
close(fd);
```

**Problem.** The 42 tester does `POST /directory/youpla.bla`. That file does not exist, but the tester expects the CGI to answer. `cgi_tester` does not read the file; it answers for any `.bla` URL. We gave **404**.

**Now** (`Response.cpp:287`, called at `:318-319`): the same checks, unchanged, moved into a function that runs **only when the file exists**:

```cpp
static void checkScript(const std::string &script, const struct stat &s)
{
    if (!S_ISREG(s.st_mode) || access(script.c_str(), R_OK) != 0)
        throw 403;
    safeParents(script);
    int fd = open(script.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        throw 403;
    close(fd);
}
```

```cpp
if (exists(script, s))
    checkScript(script, s);
interpreter = l._cgiPath;
return true;
```

**How it works.**

| Script file | Result |
|---|---|
| exists | same security checks as before (regular file, readable, safe parents, no symlink) |
| does not exist | the CGI starts anyway. For Python, `python3 missing.py` exits with code 2, so `finish()` gives **502**. |

**Known trade-off.** NGINX + PHP-FPM would answer 404 for a missing `.py`. We chose to pass the 42 tester. If you prefer 404 for Python, the decision is in this one `if`.

**Check:**

```
$ curl -s -o /dev/null -w '%{http_code}\n' -X POST --data abc http://localhost:8090/directory/youpla.bla
200
```

---

## B7 · Folder with a missing `index` file → 404

**Before** (in `build()`, folder case):

```cpp
if (!l._autoindex)
    throw 403;
```

**Problem.** The 42 tester does `GET /directory/Yeah/`. That folder has no `youpi.bad_extension` (the configured `index`) and autoindex is off. It expects **404**; we gave 403.

**Now** (`Response.cpp:499`):

```cpp
if (!l._autoindex)
    throw l._index.empty() ? 403 : 404;
```

**How it works.**

| Case | Result |
|---|---|
| `index` is configured but the file is missing | **404**: the page that was asked for does not exist |
| no `index` configured, autoindex off | **403**: listing the folder is forbidden. This is what NGINX does. |

**Check:**

```
$ curl -s -o /dev/null -w '%{http_code}\n' http://localhost:8090/directory/Yeah/
404
```

(Without the final `/` you get `301` to `/directory/Yeah/` first. That is unchanged.)

---

## B8 · 405 before 501 in `route()`

**Before:**

```cpp
if (r._method != "GET" && r._method != "POST" && r._method != "DELETE")
    throw 501;
if (... method not in allow_methods ...)
    throw 405;
```

**Problem.** The 42 tester does `HEAD /` on a location with `allow_methods GET`. It expects **405** (the method exists, but it is not allowed here). We gave 501.

**Now** (`Response.cpp:209-214`): the two checks are swapped:

```cpp
if (!best->_allowedMethods.empty() &&
    std::find(best->_allowedMethods.begin(), best->_allowedMethods.end(), r._method) ==
        best->_allowedMethods.end())
    throw 405;
if (r._method != "GET" && r._method != "POST" && r._method != "DELETE")
    throw 501;
```

**How it works.**

| Method | Result |
|---|---|
| a real HTTP method not in the location's list | 405 |
| a real HTTP method allowed by the config but that we do not implement (e.g. `allow_methods PUT`) | 501 |
| an unknown word like `FOO` | stopped earlier by the parser with 501 |

Part A changed the same way: before, the parser refused everything except GET, POST and DELETE.

**Check:**

```
$ curl -s -o /dev/null -w '%{http_code}\n' -I http://localhost:8090/
405
$ curl -s -o /dev/null -w '%{http_code}\n' -X FOO http://localhost:8090/
501
```

---

## B9 · `client_max_body_size` inside a location

**Before:**

```cpp
if (r._body.size() > c._clientMaxBodySize)
    throw 413;
```

**Problem.** The 42 tester config needs a limit of 100 bytes on `/post_body` only, while the server allows 200M:

```
location /post_body {
    client_max_body_size 100;
    ...
}
```

The old code only knew the server's limit, so 101 bytes were accepted.

**Now** (`Response.cpp:215-217`):

```cpp
size_t limit = best->_clientMaxBodySize ? best->_clientMaxBodySize : c._clientMaxBodySize;
if (r._body.size() > limit)
    throw 413;
```

**How it works.** Part A added `Location::_clientMaxBodySize` (`headers/Location.hpp`). It is 0 when the location does not set it, and 0 means "use the server's". The config parser accepts the directive inside a location. The request parser already refuses a too-big body with 413 as soon as the headers arrive. This line is the second safety.

**Check:**

```
$ curl -s -o /dev/null -w '%{http_code}\n' -X POST --data "$(head -c 101 /dev/zero | tr '\0' a)" http://localhost:8090/post_body
413
$ curl -s -o /dev/null -w '%{http_code}\n' -X POST --data "$(head -c 100 /dev/zero | tr '\0' a)" http://localhost:8090/post_body
201
```

---

## B10 · `freeName()`: a 2nd upload with the same name

**Problem.** `upload()` opens the target with `O_CREAT | O_EXCL`, which is good because it never overwrites. But the 42 tester posts to `/post_body` several times, and every upload is named `upload.bin`. The 2nd one failed with **409**.

**Now** (`Response.cpp:352`, called at `:432`):

```cpp
static std::string freeName(const std::string &directory, const std::string &name)
{
    struct stat s;
    if (!exists(join(directory, name), s))
        return name;
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0)
        dot = name.size();
    for (int i = 1; i < 10000; ++i)
    {
        std::ostringstream candidate;
        candidate << name.substr(0, dot) << "_" << i << name.substr(dot);
        if (!exists(join(directory, candidate.str()), s))
            return candidate.str();
    }
    throw 409;
}
```

**How it works.**

- Names go `upload.bin` → `upload_1.bin` → `upload_2.bin`… The number goes before the extension.
- A name with no dot, or starting with a dot (`.env`), gets the number at the end: `.env_1`.
- After 9999 tries it still gives 409.
- `O_EXCL` stays, so if two uploads pick the same free name at the same moment, the second still fails safely and nothing is overwritten.

**Check** (run twice):

```
$ curl -s -o /dev/null -w '%{http_code}\n' -X POST --data "$(head -c 100 /dev/zero | tr '\0' a)" http://localhost:8090/post_body
201
$ curl -s -o /dev/null -w '%{http_code}\n' -X POST --data "$(head -c 100 /dev/zero | tr '\0' a)" http://localhost:8090/post_body
201
$ ls tests/uploads
upload.bin  upload_1.bin
```

---

## What did NOT change

Everything else in your two files is exactly as you wrote it:

- **`Response`:**
  - `build()`, `error()` and error pages,
  - `pack()`, `cgiResponse()` (`Status:`, `Location:` → 302, default `Content-Type`, 502 when the empty line is missing),
  - MIME types, autoindex `listing()`, redirects,
  - `DELETE`, multipart parsing in `upload()`,
  - `safeParents()`, `escape()`, `encode()`.
- **`Cgi`:**
  - the temp-file design (body → in file → stdin, stdout → out file; no pipes, so nothing to `poll()`),
  - the environment list,
  - `fork` + `dup2` + `chdir` + `execve`,
  - `finish()` with `waitpid(WNOHANG)`, the 5 s limit → 504, exit code ≠ 0 → 502,
  - `~Cgi()`, `terminateChild()`, `retired[]` and `reap()`.

## Rule for next time

- Part A files (`Server`, `Connection`, `HttpRequest`, `ConfigParser`, `ServerConfig`, `Location`) are changed only by Part A. Part B files (`Response`, `Cgi`) only by Part B.
- If you need something on the other side, ask.
- Pull before you start, so you work on the latest `main`.

## Questions an evaluator may ask about these parts

| Question | Short answer |
|---|---|
| Why does the CGI use temp files and not pipes? | The subject exempts regular disk files from `poll()`. With files there is nothing to watch. `waitpid(WNOHANG)` on every loop turn tells us when the script is done. |
| How do you avoid leaking fds into the CGI without `F_SETFD`? | `closeInheritedFds()` in the child, after `dup2`, before `execve`. |
| Why `../../tests/cgi_tester`? | The child `chdir`s into the script's folder, as the subject asks, so a relative interpreter path must be rebuilt from there. `getcwd`/`realpath` are not allowed. |
| What if a script never ends? | After 5 s `finish()` kills it and answers 504. The loop never waits for it. |
| What if the client leaves while the script runs? | `~Connection` → `~Cgi` kills the script and deletes both temp files. |
