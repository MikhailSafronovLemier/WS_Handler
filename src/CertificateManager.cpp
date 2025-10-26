#include "../include/CertificateManager.hpp"
#include "../include/Dot1xConfigurator.hpp"
#include <iostream>

bool CertificateManager::configureDot1xCertificates(const nlohmann::json& config) {
    std::cout << "🔧 CertificateManager: Starting 802.1x configuration..." << std::endl;
    
    // Делегируем всю работу Dot1xConfigurator
    return Dot1xConfigurator::configureEAPTLS(config);
}