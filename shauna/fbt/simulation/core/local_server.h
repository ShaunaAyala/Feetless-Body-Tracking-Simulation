#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace shauna::fbt::simulation
{
struct http_request
{
	std::string method;
	std::string path;
	std::map<std::string, std::string> headers;
	std::string body;
};

struct http_response
{
	int status = 200;
	std::string body;
};

class local_server
{
	struct impl;
	std::unique_ptr<impl> self;

public:
	static constexpr size_t max_header = 16 * 1024;
	static constexpr size_t max_body = 256 * 1024;

	explicit local_server(std::function<http_response(const http_request &)>);
	~local_server();

	uint16_t port() const;
};
}
