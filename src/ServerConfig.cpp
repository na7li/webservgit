#include "../headers/ServerConfig.hpp"

// Default client body limit: 1 MB (overridden by the config file).
ServerConfig::ServerConfig() : _port(0), _clientMaxBodySize(1048576)
{
}