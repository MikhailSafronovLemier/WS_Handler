#pragma once
#include <string>

class FTPClient {
public:
    FTPClient();
    ~FTPClient();
    
    bool downloadFile(const std::string& ftpServer, 
                     const std::string& username, 
                     const std::string& password,
                     const std::string& remoteFile, 
                     const std::string& localPath);
};