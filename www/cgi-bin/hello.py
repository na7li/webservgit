import os
import sys

method = os.environ.get("REQUEST_METHOD", "")
query = os.environ.get("QUERY_STRING", "")
body = sys.stdin.read()

print("Content-Type: text/html")
print()
print("<!DOCTYPE html>")
print("<html><body>")
print("<h1>Hello from CGI</h1>")
print("<p>Method: " + method + "</p>")
print("<p>Query string: " + query + "</p>")
print("<p>Body: " + body + "</p>")
print('<p><a href="/">Back</a></p>')
print("</body></html>")
