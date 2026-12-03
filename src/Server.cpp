#include "../headers/Server.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <ctime>

Server::Server(const std::vector<ServerConfig> &configs)
{
	openListeners(configs);
}

Server::~Server()
{
	std::map<int, Connection *>::iterator it = _connections.begin();
	while (it != _connections.end())
	{
		close(it->first);
		delete it->second;
		++it;
	}
	std::map<int, std::vector<ServerConfig> >::iterator lit = _listenConfigs.begin();
	while (lit != _listenConfigs.end())
	{
		close(lit->first);
		++lit;
	}
}

void Server::openListeners(const std::vector<ServerConfig> &configs)
{
	std::map<std::string, std::vector<ServerConfig> >	groups;

	for (size_t i = 0; i < configs.size(); ++i)
		groups[endpointKey(configs[i])].push_back(configs[i]);

	std::map<std::string, std::vector<ServerConfig> >::iterator it;
	for (it = groups.begin(); it != groups.end(); ++it)
	{
		const ServerConfig &endpoint = it->second[0];
		int fd = createListenSocket(endpoint._host, endpoint._port);
		_listenConfigs[fd] = it->second;
		watchFd(fd, POLLIN);
	}
}

static std::string addressText(in_addr address)
{
	unsigned long		ip = ntohl(address.s_addr);
	std::ostringstream	text;

	text << ((ip >> 24) & 255) << "." << ((ip >> 16) & 255) << "."
		 << ((ip >> 8) & 255) << "." << (ip & 255);
	return text.str();
}

static void closeAndThrow(int fd, const std::string &message)
{
	close(fd);
	throw std::runtime_error(message);
}

std::string Server::endpointKey(const ServerConfig &config) const
{
	std::ostringstream	key;

	key << addressText(resolveHost(config._host)) << ":" << config._port;
	return key.str();
}

in_addr Server::resolveHost(const std::string &host) const
{
	struct addrinfo	hints;
	struct addrinfo	*result;

	std::memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	int status = getaddrinfo(host.c_str(), NULL, &hints, &result);
	if (status != 0)
		throw std::runtime_error("getaddrinfo() failed for '" + host + "': " + gai_strerror(status));
	in_addr address = ((struct sockaddr_in *)result->ai_addr)->sin_addr;
	freeaddrinfo(result);
	return address;
}

int Server::createListenSocket(const std::string &host, int port)
{
	struct sockaddr_in address;
	std::memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr = resolveHost(host);
	address.sin_port = htons(port);

	std::ostringstream	where;
	where << host << ":" << port;

	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0)
		throw std::runtime_error("socket() failed for " + where.str());

	int enable = 1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
	if (!makeNonBlocking(fd))
		closeAndThrow(fd, "fcntl() failed for " + where.str());
	if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0)
		closeAndThrow(fd, "bind() failed for " + where.str());
	if (listen(fd, 128) < 0)
		closeAndThrow(fd, "listen() failed for " + where.str());
	return fd;
}

bool Server::isListenSocket(int fd) const
{
	return _listenConfigs.find(fd) != _listenConfigs.end();
}

Connection *Server::findConnection(int fd) const
{
	std::map<int, Connection *>::const_iterator	it = _connections.find(fd);

	if (it == _connections.end())
		return NULL;
	return it->second;
}

bool Server::makeNonBlocking(int fd)
{
	return fcntl(fd, F_SETFL, O_NONBLOCK) >= 0;
}

void Server::watchFd(int fd, short events)
{
	struct pollfd entry;

	entry.fd = fd;
	entry.events = events;
	entry.revents = 0;
	_pollFds.push_back(entry);
}

void Server::start()
{
	while (true)
	{
		updateWriteInterest();
		if (poll(&_pollFds[0], _pollFds.size(), POLL_TIMEOUT_MS) > 0)
			processReadyFds();
		checkCgis();
		closeIdleConnections();
		removeClosedConnections();
		Cgi::reap();
	}
}

void Server::updateWriteInterest()
{
	for (size_t i = 0; i < _pollFds.size(); ++i)
	{
		int	fd = _pollFds[i].fd;

		if (isListenSocket(fd))
		{
			_pollFds[i].events = (_connections.size() < MAX_CLIENTS) ? POLLIN : 0;
			continue;
		}
		Connection	*connection = findConnection(fd);
		if (connection != NULL)
			_pollFds[i].events = eventsFor(connection);
	}
}

void Server::processReadyFds()
{
	for (size_t i = 0; i < _pollFds.size(); ++i)
	{
		int		fd = _pollFds[i].fd;
		short	happened = _pollFds[i].revents;

		if (happened == 0)
			continue;
		try
		{
			handleReadyFd(fd, happened);
		}
		catch (...)
		{
			if (!isListenSocket(fd))
				scheduleClose(fd);
		}
	}
}

void Server::handleReadyFd(int fd, short happened)
{
	if (isListenSocket(fd))
	{
		if (happened & POLLIN)
			acceptConnection(fd);
		return;
	}

	Connection	*connection = findConnection(fd);
	if (connection == NULL)
		return;
	if (happened & (POLLERR | POLLNVAL))
		scheduleClose(fd);
	else if ((happened & POLLIN) && !connection->receive())
		scheduleClose(fd);
	else if ((happened & POLLOUT) && !connection->sendData())
		scheduleClose(fd);
	else if ((happened & POLLHUP) && !(happened & POLLIN))
		scheduleClose(fd);
}

void Server::acceptConnection(int listenFd)
{
	struct sockaddr_in	client;
	socklen_t			size = sizeof(client);
	int					fd = accept(listenFd, (struct sockaddr *)&client, &size);

	if (fd < 0)
		return;
	try
	{
		registerConnection(fd, listenFd, addressText(client.sin_addr));
	}
	catch (...)
	{
		if (findConnection(fd) != NULL)
			closeConnection(fd);
		else
			close(fd);
	}
}

void Server::registerConnection(int fd, int listenFd, const std::string &remote)
{
	if (!makeNonBlocking(fd))
		throw std::runtime_error("fcntl() failed");

	Connection	*connection = new Connection(fd, _listenConfigs[listenFd], remote);
	try
	{
		_connections.insert(std::make_pair(fd, connection));
	}
	catch (...)
	{
		delete connection;
		throw;
	}
	watchFd(fd, POLLIN);
}

short Server::eventsFor(const Connection *connection) const
{
	if (connection->hasDataToSend())
		return POLLOUT;
	if (connection->isWaitingForCgi())
		return 0;
	return POLLIN;
}

void Server::checkCgis()
{
	std::map<int, Connection *>::iterator	it;
	for (it = _connections.begin(); it != _connections.end(); ++it)
	{
		try
		{
			it->second->checkCgi();
		}
		catch (...)
		{
			scheduleClose(it->first);
		}
	}
}

void Server::closeIdleConnections()
{
	std::time_t	now = std::time(NULL);

	std::map<int, Connection *>::iterator	it;
	for (it = _connections.begin(); it != _connections.end(); ++it)
	{
		if (!it->second->isIdle(now))
			continue;
		try
		{
			if (!it->second->handleTimeout())
				scheduleClose(it->first);
		}
		catch (...)
		{
			scheduleClose(it->first);
		}
	}
}

void Server::scheduleClose(int fd)
{
	_closedFds.push_back(fd);
}

void Server::removeClosedConnections()
{
	for (size_t i = 0; i < _closedFds.size(); ++i)
		closeConnection(_closedFds[i]);
	_closedFds.clear();
}

void Server::closeConnection(int fd)
{
	if (_connections.find(fd) == _connections.end())
		return;

	close(fd);
	delete _connections[fd];
	_connections.erase(fd);
	for (size_t i = 0; i < _pollFds.size(); ++i)
	{
		if (_pollFds[i].fd == fd)
		{
			_pollFds.erase(_pollFds.begin() + i);
			break;
		}
	}
}
