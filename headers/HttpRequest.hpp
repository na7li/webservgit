#ifndef HTTPREQUEST_HPP
# define HTTPREQUEST_HPP

# include <string>
# include <vector>
# include <map>

# include "ServerConfig.hpp"

struct HttpRequest
{
	enum State
	{
		INCOMPLETE,
		COMPLETE,
		FAILED
	};

	std::string							_method;
	std::string							_path;
	std::string							_query;
	std::string							_version;
	std::map<std::string, std::string>	_headers;
	std::string							_body;
	State								_state;
	int									_status;

	HttpRequest();

	State				parse(std::string &buffer, const std::vector<ServerConfig> &configs);
	const ServerConfig	&matchServer(const std::vector<ServerConfig> &configs) const;

	private:
		enum Phase
		{
			HEADERS,
			LENGTH_BODY,
			CHUNK_SIZE,
			CHUNK_DATA,
			CHUNK_END,
			TRAILERS,
			DONE
		};

		enum Limits
		{
			MAX_HEADER_SIZE = 8192,
			MAX_CHUNK_LINE = 1024
		};

		Phase	_phase;
		size_t	_bodyLimit;
		size_t	_remaining;

		State	fail(int status);
		State	step(std::string &buffer);
		State	parseHead(std::string &buffer, const std::vector<ServerConfig> &configs);
		int		parseRequestLine(const std::string &line);
		bool	parseTarget(const std::string &target);
		bool	parseHeaders(const std::vector<std::string> &lines);
		int		checkRequestLine() const;
		State	startBody();
		State	startLengthBody(const std::string &value);
		State	readLengthBody(std::string &buffer);
		State	readChunkSize(std::string &buffer);
		State	readChunkData(std::string &buffer);
		State	readChunkEnd(std::string &buffer);
		State	readTrailers(std::string &buffer);
		const Location	*matchLocation(const ServerConfig &server) const;
		size_t	bodyLimitFor(const ServerConfig &server) const;
		bool	hasHeader(const std::string &name) const;
		std::string	header(const std::string &name) const;
};

#endif
