#pragma once
#include <string>

class RequestHandler {
public:
    static std::string handleRequest(const std::string& message);
    
private:
    static std::string createErrorResponse(const std::string& message);
};