#include "../headers/Server.hpp"
#include "../headers/ConfigParser.hpp"

#include <iostream>
#include <string>
#include <exception>
#include <csignal>

int main(int argc, char **argv)
{
	if (argc > 2)
	{
		std::cerr << "Usage: " << argv[0] << " [configuration file]" << std::endl;
		return (1);
	}

	std::string	path = (argc == 2) ? argv[1] : "config/default.conf";

	std::signal(SIGPIPE, SIG_IGN);
	try
	{
		ConfigParser				parser;
		std::vector<ServerConfig>	configs = parser.parse(path);
		Server						server(configs);
		server.start();
	}
	catch (const std::exception &e)
	{
		std::cerr << "Error: " << e.what() << std::endl;
		return (1);
	}
	return (0);
}
