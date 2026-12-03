#ifndef SERVER_HPP
# define SERVER_HPP

# include <string>
# include <vector>
# include <map>
# include <poll.h>
# include <netinet/in.h>

# include "Connection.hpp"
# include "ServerConfig.hpp"

class Server
{
	private:
		enum Limits
		{
			POLL_TIMEOUT_MS = 100,
			MAX_CLIENTS = 900
		};

		std::map<int, std::vector<ServerConfig> >	_listenConfigs;
		std::vector<struct pollfd>					_pollFds;
		std::map<int, Connection *>					_connections;
		std::vector<int>							_closedFds;

		Server(const Server &other);
		Server &operator=(const Server &other);

		void		openListeners(const std::vector<ServerConfig> &configs);
		std::string	endpointKey(const ServerConfig &config) const;
		in_addr		resolveHost(const std::string &host) const;
		int			createListenSocket(const std::string &host, int port);
		bool		isListenSocket(int fd) const;
		Connection	*findConnection(int fd) const;
		bool		makeNonBlocking(int fd);
		void		watchFd(int fd, short events);
		void		updateWriteInterest();
		void		processReadyFds();
		void		handleReadyFd(int fd, short happened);
		void		acceptConnection(int listenFd);
		void		registerConnection(int fd, int listenFd, const std::string &remote);
		short		eventsFor(const Connection *connection) const;
		void		checkCgis();
		void		closeIdleConnections();
		void		scheduleClose(int fd);
		void		removeClosedConnections();
		void		closeConnection(int fd);

	public:
		Server(const std::vector<ServerConfig> &configs);
		~Server();

		void	start();
};

#endif
