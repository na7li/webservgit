#ifndef CONNECTION_HPP
# define CONNECTION_HPP

# include <string>
# include <vector>
# include <ctime>

# include "HttpRequest.hpp"
# include "ServerConfig.hpp"
# include "Cgi.hpp"

class Connection
{
	private:
		enum Limits
		{
			IDLE_TIMEOUT = 30,
			RECV_SIZE = 65536
		};

		int									_fd;
		const std::vector<ServerConfig>		&_configs;
		std::string							_remote;
		std::string							_incoming;
		std::string							_outgoing;
		bool								_responseReady;
		bool								_receivedData;
		std::time_t							_lastActivity;
		HttpRequest							_request;
		Cgi									*_cgi;

		Connection(const Connection &other);
		Connection &operator=(const Connection &other);

		void	prepareResponse();
		void	prepareError(int code);
		void	setResponse(const std::string &response);
		void	startCgi(const ServerConfig &config, const std::string &script,
					const std::string &interpreter);
		void	stopCgi();
		void	handleResponseError(int code, const ServerConfig &config);

	public:
		Connection(int fd, const std::vector<ServerConfig> &configs, const std::string &remote);
		~Connection();

		bool	hasDataToSend() const;
		bool	isWaitingForCgi() const;
		bool	receive();
		bool	sendData();
		void	checkCgi();
		bool	isIdle(std::time_t now) const;
		bool	handleTimeout();
};

#endif
