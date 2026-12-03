#include "../headers/HttpRequest.hpp"

#include <algorithm>
#include <sstream>
#include <cctype>

static std::string toLower(const std::string &text)
{
	std::string	result = text;

	for (size_t i = 0; i < result.size(); ++i)
		result[i] = std::tolower(static_cast<unsigned char>(result[i]));
	return result;
}

static std::string trim(const std::string &text)
{
	std::string::size_type	start = text.find_first_not_of(" \t");
	std::string::size_type	end = text.find_last_not_of(" \t");

	if (start == std::string::npos)
		return "";
	return text.substr(start, end - start + 1);
}

static std::vector<std::string> splitLines(const std::string &head)
{
	std::vector<std::string>	lines;
	std::string::size_type		start = 0;
	std::string::size_type		pos;

	while ((pos = head.find("\r\n", start)) != std::string::npos)
	{
		lines.push_back(head.substr(start, pos - start));
		start = pos + 2;
	}
	lines.push_back(head.substr(start));
	return lines;
}

static bool isUpperWord(const std::string &word)
{
	if (word.empty())
		return false;
	for (size_t i = 0; i < word.size(); ++i)
		if (!std::isupper(static_cast<unsigned char>(word[i])))
			return false;
	return true;
}

static bool isKnownMethod(const std::string &method)
{
	return method == "GET" || method == "POST" || method == "DELETE" || method == "HEAD"
		|| method == "PUT" || method == "PATCH" || method == "OPTIONS"
		|| method == "CONNECT" || method == "TRACE";
}

static bool isVersionFormat(const std::string &version)
{
	return version.size() == 8 && version.compare(0, 5, "HTTP/") == 0
		&& std::isdigit(static_cast<unsigned char>(version[5]))
		&& version[6] == '.'
		&& std::isdigit(static_cast<unsigned char>(version[7]));
}

static int hexValue(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static bool percentDecode(const std::string &text, std::string &out)
{
	out.clear();
	for (size_t i = 0; i < text.size(); ++i)
	{
		if (text[i] != '%')
		{
			out += text[i];
			continue;
		}
		if (i + 2 >= text.size())
			return false;
		int	high = hexValue(text[i + 1]);
		int	low = hexValue(text[i + 2]);
		if (high < 0 || low < 0 || (high == 0 && low == 0))
			return false;
		out += static_cast<char>(high * 16 + low);
		i += 2;
	}
	return true;
}

static bool endsAsDirectory(const std::string &path)
{
	std::string::size_type	slash = path.rfind('/');
	std::string				last = path.substr(slash + 1);

	return last.empty() || last == "." || last == "..";
}

static bool normalizePath(const std::string &path, std::string &out)
{
	std::vector<std::string>	parts;
	std::string::size_type		start = 1;

	while (start <= path.size())
	{
		std::string::size_type	slash = path.find('/', start);
		if (slash == std::string::npos)
			slash = path.size();
		std::string	part = path.substr(start, slash - start);
		if (part == "..")
		{
			if (parts.empty())
				return false;
			parts.pop_back();
		}
		else if (!part.empty() && part != ".")
			parts.push_back(part);
		start = slash + 1;
	}
	out.clear();
	for (size_t i = 0; i < parts.size(); ++i)
		out += "/" + parts[i];
	if (out.empty() || endsAsDirectory(path))
		out += "/";
	return true;
}

static bool prefixMatches(const std::string &path, const std::string &prefix)
{
	if (path.compare(0, prefix.size(), prefix) != 0)
		return false;
	return prefix == "/" || prefix[prefix.size() - 1] == '/' || path.size() == prefix.size()
		|| path[prefix.size()] == '/';
}

static bool parseHexSize(const std::string &text, size_t &size)
{
	if (text.empty() || text.size() > 15)
		return false;
	size = 0;
	for (size_t i = 0; i < text.size(); ++i)
	{
		int	digit = hexValue(text[i]);
		if (digit < 0)
			return false;
		size = size * 16 + digit;
	}
	return true;
}

HttpRequest::HttpRequest()
	: _state(INCOMPLETE), _status(0), _phase(HEADERS), _bodyLimit(0), _remaining(0)
{
}

HttpRequest::State HttpRequest::parse(std::string &buffer, const std::vector<ServerConfig> &configs)
{
	if (_state != INCOMPLETE)
		return _state;
	if (_phase == HEADERS)
		_state = parseHead(buffer, configs);
	while (_state == INCOMPLETE && _phase != HEADERS)
	{
		Phase	phaseBefore = _phase;
		size_t	sizeBefore = buffer.size();

		_state = step(buffer);
		if (_state == INCOMPLETE && _phase == phaseBefore && buffer.size() == sizeBefore)
			break;
	}
	return _state;
}

const ServerConfig &HttpRequest::matchServer(const std::vector<ServerConfig> &configs) const
{
	std::string	host = toLower(header("host"));

	host = host.substr(0, host.find(':'));
	for (size_t i = 0; i < configs.size(); ++i)
		for (size_t j = 0; j < configs[i]._serverNames.size(); ++j)
			if (toLower(configs[i]._serverNames[j]) == host)
				return configs[i];
	return configs[0];
}

HttpRequest::State HttpRequest::fail(int status)
{
	_status = status;
	_phase = DONE;
	return FAILED;
}

HttpRequest::State HttpRequest::step(std::string &buffer)
{
	if (_phase == LENGTH_BODY)
		return readLengthBody(buffer);
	if (_phase == CHUNK_SIZE)
		return readChunkSize(buffer);
	if (_phase == CHUNK_DATA)
		return readChunkData(buffer);
	if (_phase == CHUNK_END)
		return readChunkEnd(buffer);
	if (_phase == TRAILERS)
		return readTrailers(buffer);
	return COMPLETE;
}

HttpRequest::State HttpRequest::parseHead(std::string &buffer, const std::vector<ServerConfig> &configs)
{
	while (buffer.compare(0, 2, "\r\n") == 0)
		buffer.erase(0, 2);

	std::string::size_type	end = buffer.find("\r\n\r\n");
	if (end == std::string::npos)
		return buffer.size() > MAX_HEADER_SIZE ? fail(431) : INCOMPLETE;
	if (end > MAX_HEADER_SIZE)
		return fail(431);

	std::vector<std::string>	lines = splitLines(buffer.substr(0, end));
	buffer.erase(0, end + 4);

	int	status = parseRequestLine(lines[0]);
	if (status != 0)
		return fail(status);
	if (!parseHeaders(lines))
		return fail(400);
	if (_version == "HTTP/1.1" && !hasHeader("host"))
		return fail(400);
	_bodyLimit = bodyLimitFor(matchServer(configs));
	return startBody();
}

int HttpRequest::parseRequestLine(const std::string &line)
{
	std::istringstream	stream(line);
	std::string			target;
	std::string			extra;

	if (!(stream >> _method >> target >> _version) || (stream >> extra))
		return 400;

	int	status = checkRequestLine();
	if (status != 0)
		return status;
	if (!parseTarget(target))
		return 400;
	return 0;
}

int HttpRequest::checkRequestLine() const
{
	if (!isUpperWord(_method) || !isVersionFormat(_version))
		return 400;
	if (!isKnownMethod(_method))
		return 501;
	if (_version != "HTTP/1.1" && _version != "HTTP/1.0")
		return 505;
	return 0;
}

bool HttpRequest::parseTarget(const std::string &target)
{
	if (target.empty() || target[0] != '/')
		return false;

	std::string::size_type	mark = target.find('?');
	std::string				decoded;

	if (mark != std::string::npos)
		_query = target.substr(mark + 1);
	return percentDecode(target.substr(0, mark), decoded) && normalizePath(decoded, _path);
}

bool HttpRequest::parseHeaders(const std::vector<std::string> &lines)
{
	for (size_t i = 1; i < lines.size(); ++i)
	{
		const std::string		&line = lines[i];
		std::string::size_type	colon = line.find(':');

		if (colon == std::string::npos || colon == 0 || line[0] == ' ' || line[0] == '\t')
			return false;

		std::string	name = toLower(line.substr(0, colon));
		std::string	value = trim(line.substr(colon + 1));
		if (name.find_first_of(" \t") != std::string::npos)
			return false;
		if ((name == "host" || name == "content-length") && hasHeader(name))
			return false;
		_headers[name] = value;
	}
	return true;
}

HttpRequest::State HttpRequest::startBody()
{
	bool	chunked = hasHeader("transfer-encoding");

	if (chunked && hasHeader("content-length"))
		return fail(400);
	if (chunked)
	{
		if (toLower(header("transfer-encoding")) != "chunked")
			return fail(501);
		_phase = CHUNK_SIZE;
		return INCOMPLETE;
	}
	if (hasHeader("content-length"))
		return startLengthBody(header("content-length"));
	_phase = DONE;
	return COMPLETE;
}

HttpRequest::State HttpRequest::startLengthBody(const std::string &value)
{
	if (value.empty() || value.size() > 18
		|| value.find_first_not_of("0123456789") != std::string::npos)
		return fail(400);

	std::istringstream	stream(value);
	size_t				length = 0;

	stream >> length;
	if (length > _bodyLimit)
		return fail(413);
	_remaining = length;
	if (length == 0)
	{
		_phase = DONE;
		return COMPLETE;
	}
	_phase = LENGTH_BODY;
	return INCOMPLETE;
}

HttpRequest::State HttpRequest::readLengthBody(std::string &buffer)
{
	size_t	take = std::min(_remaining, buffer.size());

	_body.append(buffer, 0, take);
	buffer.erase(0, take);
	_remaining -= take;
	if (_remaining > 0)
		return INCOMPLETE;
	_phase = DONE;
	return COMPLETE;
}

HttpRequest::State HttpRequest::readChunkSize(std::string &buffer)
{
	std::string::size_type	end = buffer.find("\r\n");
	if (end == std::string::npos)
		return buffer.size() > MAX_CHUNK_LINE ? fail(400) : INCOMPLETE;

	std::string	line = trim(buffer.substr(0, buffer.find_first_of(";\r")));
	size_t		size;

	buffer.erase(0, end + 2);
	if (!parseHexSize(line, size))
		return fail(400);
	if (size == 0)
	{
		_phase = TRAILERS;
		return INCOMPLETE;
	}
	if (size > _bodyLimit - _body.size())
		return fail(413);
	_remaining = size;
	_phase = CHUNK_DATA;
	return INCOMPLETE;
}

HttpRequest::State HttpRequest::readChunkData(std::string &buffer)
{
	size_t	take = std::min(_remaining, buffer.size());

	_body.append(buffer, 0, take);
	buffer.erase(0, take);
	_remaining -= take;
	if (_remaining == 0)
		_phase = CHUNK_END;
	return INCOMPLETE;
}

HttpRequest::State HttpRequest::readChunkEnd(std::string &buffer)
{
	if (buffer.size() < 2)
		return INCOMPLETE;
	if (buffer.compare(0, 2, "\r\n") != 0)
		return fail(400);
	buffer.erase(0, 2);
	_phase = CHUNK_SIZE;
	return INCOMPLETE;
}

HttpRequest::State HttpRequest::readTrailers(std::string &buffer)
{
	std::string::size_type	end = buffer.find("\r\n");
	if (end == std::string::npos)
		return buffer.size() > MAX_HEADER_SIZE ? fail(431) : INCOMPLETE;

	buffer.erase(0, end + 2);
	if (end != 0)
		return INCOMPLETE;
	_phase = DONE;
	return COMPLETE;
}

const Location *HttpRequest::matchLocation(const ServerConfig &server) const
{
	const Location	*best = NULL;

	for (size_t i = 0; i < server._locations.size(); ++i)
	{
		const std::string	&prefix = server._locations[i]._path;
		if (prefixMatches(_path, prefix) && (best == NULL || prefix.size() > best->_path.size()))
			best = &server._locations[i];
	}
	return best;
}

size_t HttpRequest::bodyLimitFor(const ServerConfig &server) const
{
	const Location	*location = matchLocation(server);

	if (location != NULL && location->_clientMaxBodySize != 0)
		return location->_clientMaxBodySize;
	return server._clientMaxBodySize;
}

bool HttpRequest::hasHeader(const std::string &name) const
{
	return _headers.find(name) != _headers.end();
}

std::string HttpRequest::header(const std::string &name) const
{
	std::map<std::string, std::string>::const_iterator	it = _headers.find(name);

	if (it == _headers.end())
		return "";
	return it->second;
}
