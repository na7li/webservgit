*This project has been created as part of the 42 curriculum by mnahli, XXXXXXXXXXXXXX.*

# webserv

## Description

webserv is an HTTP/1.1 web server written in C++98. It reads a configuration file inspired by NGINX, listens on one or more ports, and answers browsers and tools such as `curl`.

The goal of the project is to understand how a web server works from the inside: sockets, non-blocking I/O, the HTTP request and response format, status codes, file uploads and CGI.

Main features:

- One `poll()` loop for every socket: the listening sockets, the clients and the CGI pipes. All sockets are non-blocking, so one slow client never blocks the others.
- Methods `GET`, `POST` and `DELETE`.
- Static files, index files, directory listing (`autoindex`) and redirections (`return`).
- File uploads: raw body, `Transfer-Encoding: chunked` and `multipart/form-data`.
- CGI chosen by file extension (for example `.py` with `python3`), run with `fork` and `execve`.
- Default error pages, or custom ones with `error_page`.
- Body size limit per server or per location (`client_max_body_size`), answered with `413`.
- Several servers on several ports, chosen by `listen` and `server_name`.
- Timeouts: an idle client is closed after 30 seconds, a CGI that runs too long gets `504`.

The work was split in two parts:

- **mnahli**: networking (`Server`, `Connection`), configuration parsing (`ConfigParser`, `ServerConfig`, `Location`) and request parsing (`HttpRequest`).
- **XXXXXXXXXXXXXX**: responses (`Response`) and CGI (`Cgi`).

## Instructions

### Requirements

- Linux
- `c++` with C++98 support, and `make`
- `python3` at `/usr/bin/python3`, for the CGI examples

### Compile

```
make        # builds ./webserv
make clean  # removes the object files
make fclean # removes the object files and ./webserv
make re     # fclean, then all
```

### Run

```
./webserv [configuration file]
```

Without an argument, the server uses `config/default.conf`:

- `http://127.0.0.1:8080/` serves the test website in `www/`
- `http://127.0.0.1:8081/` serves a second website from `www/second/`

Some requests to try:

```
curl -i http://127.0.0.1:8080/
curl -i http://127.0.0.1:8080/files/
curl -i --data-binary @www/files/first.txt http://127.0.0.1:8080/uploads/first.txt
curl -i -X DELETE http://127.0.0.1:8080/uploads/first.txt
curl -i 'http://127.0.0.1:8080/cgi-bin/hello.py?name=ali'
```

### Configuration file

```
server {
    listen 127.0.0.1:8080;
    server_name localhost;
    client_max_body_size 10M;
    error_page 404 /errors/404.html;

    location / {
        root www;
        index index.html;
        allow_methods GET;
    }

    location /uploads {
        root www/uploads;
        autoindex on;
        allow_methods GET POST DELETE;
        upload_store www/uploads;
    }

    location /cgi-bin {
        root www/cgi-bin;
        allow_methods GET POST;
        cgi .py /usr/bin/python3;
    }

    location /old {
        return 301 /;
    }
}
```

| Directive | Where | Meaning |
|---|---|---|
| `listen` | server | `host:port` or `port` to listen on |
| `server_name` | server | names matched against the `Host` header |
| `error_page` | server | file sent for the given status codes |
| `client_max_body_size` | server, location | largest body accepted (`K`, `M`, `G` suffixes) |
| `root` | location | folder that replaces the location path |
| `index` | location | file sent when a folder is requested |
| `autoindex` | location | `on` to list the folder when there is no index |
| `allow_methods` | location | accepted methods; others get `405` |
| `return` | location | redirection: code and URL |
| `upload_store` | location | folder where `POST` bodies are saved |
| `cgi` | location | file extension and the program that runs it |

### Tests

The 42 tester (`tests/tester`, with `tests/cgi_tester` and `tests/YoupiBanane/`) runs with its own configuration:

```
./webserv config/tester.conf                 # terminal 1
./tests/tester http://localhost:8090         # terminal 2, press Enter at each step
```

Stress test and memory check:

```
# 25 clients for 10 seconds, no delay between requests (availability should stay above 99.5%)
siege -b -c 25 -t 10S http://127.0.0.1:8080/

# 25 clients, 2000 requests each
siege -b -c 25 -r 2000 http://127.0.0.1:8080/

# 50 clients on the CGI, 400 requests each
siege -b -c 50 -r 400 http://127.0.0.1:8080/cgi-bin/hello.py

# limited rate: each client waits up to 1 second between requests
siege -b -c 25 -d 1 -r 1000 http://127.0.0.1:8080/

# memory of the running server in KB: run before and after siege, it should not keep growing
ps -o rss= -p $(pgrep -x webserv)

# connections held by the server after siege: only LISTEN sockets should remain
ss -tanp | grep webserv

# run the server under valgrind, send requests, stop it with Ctrl+C, then read the leak summary
valgrind --leak-check=full --show-leak-kinds=all --track-fds=yes ./webserv
```

## Resources

- [RFC 9110: HTTP Semantics](https://www.rfc-editor.org/rfc/rfc9110)
- [RFC 9112: HTTP/1.1](https://www.rfc-editor.org/rfc/rfc9112)
- [RFC 3875: The Common Gateway Interface (CGI) 1.1](https://www.rfc-editor.org/rfc/rfc3875)
- [MDN: An overview of HTTP](https://developer.mozilla.org/en-US/docs/Web/HTTP/Overview)
- [MDN: HTTP response status codes](https://developer.mozilla.org/en-US/docs/Web/HTTP/Status)
- [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/)
- [NGINX documentation](https://nginx.org/en/docs/), used to compare behaviours
- Linux manual pages: `poll(2)`, `socket(2)`, `bind(2)`, `accept(2)`, `recv(2)`, `send(2)`, `fcntl(2)`, `fork(2)`, `execve(2)`, `waitpid(2)`
- Google Search, including its AI-generated answers (AI Overviews), for quick questions on functions, status codes and error messages
- YouTube tutorials on socket programming, building an HTTP server in C/C++, and CGI

### How AI was used

We used AI and the AI-generated answers of Google Search as learning and review tools:

- **Learning:** explanations of sockets, `poll()`, the HTTP message format, chunked bodies and CGI, with examples taken from our own code.
- **Review:** checking the code against the subject, finding bugs, and explaining each fix before it was applied.
- **Testing:** writing and running test requests (raw sockets, `curl`, `nc`), `valgrind`, and reading the results.
- **This README:** first draft.

Every change was read, tested and understood by us before it was kept.
