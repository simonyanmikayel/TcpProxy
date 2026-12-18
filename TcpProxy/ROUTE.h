#pragma once
#include "Helpers.h"

struct ROUTE
{
    std::string name;
    u_short     local_port = 0;
    u_short     remote_port = 0;
    u_short     enabled = 0;
    u_short     useSSL = 0;
    u_short     closeWhenServerDataReceived = 0;
    u_short     closeWhenClientDataReceived = 0;
    u_short     purgeReceivedPakage = 0;
    u_short     sendHalfOfData = 0;
    u_short     closeRandomly = 0;

    boolean     selected = 0;
    std::string remote_addr;
    std::string sslHost;
    boolean IsValid() { return local_port && remote_port && remote_addr.size(); }
    void deserialize(std::stringstream& s)
    {
        std::string str;
        std::getline(s, name);
        getline(s, str); enabled = std::stoi(str);
        getline(s, str); useSSL = std::stoi(str);
        getline(s, str); local_port = std::stoi(str);
        getline(s, str); remote_port = std::stoi(str);
        getline(s, remote_addr);
        getline(s, sslHost);
        //s >> name;
        //s >> local_port;
        //s >> remote_port;
        //s >> remote_addr;
        //Helpers::UnmaskWhiteSpace(name);
        //Helpers::UnmaskWhiteSpace(remote_addr);
    }
    void serialize(std::stringstream& s) const
    {
        s << name << std::endl;
        s << enabled << std::endl;
        s << useSSL << std::endl;
        s << local_port << std::endl;
        s << remote_port << std::endl;
        s << remote_addr << std::endl;
        s << sslHost << std::endl;
    }
    boolean operator == (const ROUTE& r) {
        return 
            local_port == r.local_port && 
            remote_port == r.remote_port && 
            remote_addr == r.remote_addr && 
            sslHost == r.sslHost &&
            enabled == r.enabled &&
            useSSL == r.useSSL &&
            purgeReceivedPakage == r.purgeReceivedPakage &&
            sendHalfOfData == r.sendHalfOfData &&
            closeRandomly == r.closeRandomly &&
            closeWhenServerDataReceived == r.closeWhenServerDataReceived &&
            closeWhenClientDataReceived == r.closeWhenClientDataReceived;
    }

};

