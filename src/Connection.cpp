#include "../headers/Connection.hpp"
#include "../headers/Response.hpp"

#include <sys/socket.h>

Connection::Connection(int fd, const std::vector<ServerConfig> &configs, const std::string &remote)
	: _fd(fd), _configs(configs), _remote(remote), _responseReady(false), _receivedData(false),
	  _lastActivity(std::time(NULL)), _cgi(NULL)
{
}

Connection::~Connection()
{
	delete _cgi;
}

bool Connection::hasDataToSend() const
{
	return _responseReady;
}

bool Connection::isWaitingForCgi() const
{
	return _cgi != NULL;
}

bool Connection::receive()
{
	char	buffer[RECV_SIZE];
	ssize_t	bytes = recv(_fd, buffer, sizeof(buffer), 0);

	if (bytes <= 0)
		return false;
	_lastActivity = std::time(NULL);
	_receivedData = true;
	if (_responseReady || _cgi != NULL)
		return true;
	_incoming.append(buffer, bytes);

	HttpRequest::State	state = _request.parse(_incoming, _configs);
	if (state == HttpRequest::COMPLETE)
		prepareResponse();
	else if (state == HttpRequest::FAILED)
		prepareError(_request._status);
	return true;
}

bool Connection::sendData()
{
	ssize_t	bytes = send(_fd, _outgoing.c_str(), _outgoing.size(), 0);

	if (bytes <= 0)
		return false;
	_lastActivity = std::time(NULL);
	_outgoing.erase(0, bytes);
	return !_outgoing.empty();
}

void Connection::checkCgi()
{
	if (_cgi == NULL)
		return;

	std::string	response;
	try
	{
		if (_cgi->finish(response))
		{
			stopCgi();
			setResponse(response);
		}
	}
	catch (int code)
	{
		stopCgi();
		prepareError(code);
	}
}

bool Connection::isIdle(std::time_t now) const
{
	if (_cgi != NULL)
		return false;
	return std::difftime(now, _lastActivity) >= IDLE_TIMEOUT;
}

bool Connection::handleTimeout()
{
	if (_responseReady || !_receivedData)
		return false;
	prepareError(408);
	return true;
}

void Connection::prepareResponse()
{
	const ServerConfig	&config = _request.matchServer(_configs);
	std::string			script;
	std::string			interpreter;

	try
	{
		if (Response::cgiTarget(_request, config, script, interpreter))
			startCgi(config, script, interpreter);
		else
			setResponse(Response::build(_request, config));
	}
	catch (int code)
	{
		handleResponseError(code, config);
	}
}

void Connection::startCgi(const ServerConfig &config, const std::string &script,
	const std::string &interpreter)
{
	_cgi = new Cgi;
	_cgi->start(_request, config, script, interpreter, _remote);
}

void Connection::stopCgi()
{
	delete _cgi;
	_cgi = NULL;
}

void Connection::handleResponseError(int code, const ServerConfig &config)
{
	stopCgi();
	if (code == 405)
		setResponse(Response::build(_request, config));
	else
		prepareError(code);
}

void Connection::prepareError(int code)
{
	setResponse(Response::error(code, _request.matchServer(_configs)));
}

void Connection::setResponse(const std::string &response)
{
	_outgoing = response;
	_responseReady = true;
	_lastActivity = std::time(NULL);
}
