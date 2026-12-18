#include "stdafx.h"
#include "Helpers.h"
#include "wsock.h"
#include "Router.h"
#include "Archive.h"

//https://docs.microsoft.com/en-us/windows/win32/api/mswsock/nf-mswsock-acceptex

DWORD Router::m_ID = 0;
DWORD Connection::m_ID = 0;

OVERLAPPED* Socket::GetOverlapped(IO_ACTION action)
{
	MYOVERLAPPED* p = nullptr;
	if (action == IO_ACTION::ACCEPT)
		p = &m_ovlAccept;
	else if (action == IO_ACTION::CONNECT)
		p = &m_ovlConnect;
	else if (action == IO_ACTION::RECV)
		p = &m_ovlRecv;
	else if (action == IO_ACTION::SEND)
		p = &m_ovlSend;
	else
		p = &m_ovlError;
	p->Init();
	return p;
}

void Connection::onConnect()
{
	opened = true;
	GetLocalTime(&connectTime);
	SOCKADDR_IN* localAddr = (SOCKADDR_IN*)m_AcceptSocket.addrBuf;
	SOCKADDR_IN* remoteAddr = (SOCKADDR_IN*)(m_AcceptSocket.addrBuf + Socket::addrBufLen);
	char* localName = inet_ntoa(localAddr->sin_addr);
	char* peername = inet_ntoa(remoteAddr->sin_addr);
	CONN_NODE* pNode = gArchive.getConnection(this);
	if (pNode)
	{
		pNode->connectTime = connectTime;
		pNode->opened = 1;
		if (peername)
			strncpy_s(pNode->peername, peername, _countof(pNode->peername) - 1);
		if (pNode->posInTree && pNode->parent && pNode->parent->expanded)
			::PostMessage(hwndMain, WM_UPDATE_TREE, (WPARAM)pNode->posInTree, (LPARAM)pNode->posInTree);
	}
}

void Connection::onRecv()
{
	CONN_NODE* pNode = gArchive.getConnection(this);
	if (pNode)
	{
		if (pNode->posInTree && pNode->parent && pNode->parent->expanded)
			::PostMessage(hwndMain, WM_UPDATE_TREE, (WPARAM)pNode->posInTree, (LPARAM)pNode->posInTree);
	}
}

void Connection::Close(IO_ACTION action, ERROR_SOURCE error_source, const char* func, int line, int dummy)
{ 
	if (!closed)
	{
		STDLOG("Connection closed from %s:%d: action=%s, err_src=%s", func, line, IoActionNmae(action), ErrorSourceNmae(error_source));
		closed = true;
		m_io_action = action;
		m_error_source = error_source;
		m_AcceptSocket.CloseSocket();
		m_ConnectSocket.CloseSocket();
		GetLocalTime(&closeTime);
		CONN_NODE* pNode = gArchive.getConnection(this);
		if (pNode)
		{
			pNode->closed = 1;
			pNode->action = action;
			pNode->error_source = error_source;
			pNode->closeTime = closeTime;
			if (pNode->posInTree && pNode->parent && pNode->parent->expanded)
				::PostMessage(hwndMain, WM_UPDATE_TREE, (WPARAM)pNode->posInTree, (LPARAM)pNode->posInTree);
		}
	}
}

Router::Router(const ROUTE& r) :
	m_Route{r}
	, m_ListenSocket(INVALID_SOCKET)
	, m_id(++m_ID)
{
	STDLOG("");
}

Router::~Router()
{
	STDLOG("");
}

SOCKET CreateBoundTcpSocket(u_short port = 0)
{
	SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (s != INVALID_SOCKET)
	{
		// Bind the listening socket to the local IP address and port
		SOCKADDR_IN LocalAddr;
		memset(&LocalAddr, 0, sizeof(SOCKADDR_IN));
		DWORD       b = TRUE;
		LocalAddr.sin_family = AF_INET;
		LocalAddr.sin_port = htons(port);
		LocalAddr.sin_addr.S_un.S_addr = INADDR_ANY;
		setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (LPCSTR)&b, sizeof(b));
		if (SOCKET_ERROR == bind(s, (LPSOCKADDR)&LocalAddr, sizeof(LocalAddr)))
		{
			closesocket(s);
			s = INVALID_SOCKET;
		}
	}
	return s;
}

boolean Router::StartListening(HANDLE hIoCompPort)
{
	STDLOG("");
	if (!m_Route.IsValid())
		return false;
	// Create a listening socket
	m_ListenSocket = CreateBoundTcpSocket(m_Route.local_port);
	if (m_ListenSocket == INVALID_SOCKET) 
	{
		Helpers::SysErrMessageBox("Create of ListenSocket socket on port %d failed with error: %u\n", m_Route.local_port, WSAGetLastError());
		return false;
	}

	DWORD b = 1;
	setsockopt(m_ListenSocket, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT, (LPCSTR)&b, sizeof(b));

	// Associate the listening socket with the completion port
	HANDLE hCompPort2 = CreateIoCompletionPort((HANDLE)m_ListenSocket, hIoCompPort, (u_long)0, 0);
	if (hCompPort2 == NULL) {
		Helpers::SysErrMessageBox("StartListening: CreateIoCompletionPort associate failed with error: %u\n", GetLastError());
		return false;
	}

	if (SOCKET_ERROR == listen(m_ListenSocket, SOMAXCONN))
	{
		Helpers::SysErrMessageBox("Listen of ListenSocket socket failed with error: %u\n", WSAGetLastError());
		closesocket(m_ListenSocket);
		return false;
	}

	// do first accept
	return DoAccept(hIoCompPort);
}

boolean Router::DoAccept(HANDLE hIoCompPort)
{
	// https://docs.microsoft.com/en-us/windows/win32/api/mswsock/nf-mswsock-acceptex
	STDLOG("");
	m_connections.push_back(std::make_unique<Connection>(this));
	Socket& AcceptSocket = m_connections.back()->m_AcceptSocket;

	AcceptSocket.m_s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (AcceptSocket.m_s == INVALID_SOCKET) 
	{
		Helpers::SysErrMessageBox("Create accept socket failed with error: %u\n", WSAGetLastError());
		return false;
	}	

	DWORD b = 1;
	setsockopt(AcceptSocket.m_s, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT, (LPCSTR)&b, sizeof(b));

	// Associate the accept socket with the completion port
	HANDLE hCompPort2 = CreateIoCompletionPort((HANDLE)AcceptSocket.m_s, hIoCompPort, (u_long)0, 0);
	if (hCompPort2 == NULL) 
	{
		Helpers::SysErrMessageBox("DoAccept: CreateIoCompletionPort associate failed with error: %u\n", GetLastError());
		return false;
	}

	DWORD dwBytes = 0;
	BOOL bRetVal = wsock::lpfnAcceptEx(
		m_ListenSocket, 
		AcceptSocket.m_s,
		AcceptSocket.addrBuf, //A pointer to a buffer that receives the first block of data sent on a new connection, the local address of the server, and the remote address of the client
		0, // If dwReceiveDataLength is zero, accepting the connection will not result in a receive operation. Instead, AcceptEx completes as soon as a connection arrives, without waiting for any data
		Socket::addrBufLen, //The number of bytes reserved for the local address information. This value must be at least 16 bytes more than the maximum address length for the transport protocol in use.
		Socket::addrBufLen, //The number of bytes reserved for the remote address information. This value must be at least 16 bytes more than the maximum address length for the transport protocol in use.
		&dwBytes, AcceptSocket.GetOverlapped(IO_ACTION::ACCEPT));

	if (bRetVal == FALSE)
	{
		DWORD dwError = WSAGetLastError();
		if (dwError != ERROR_IO_PENDING)
		{
			STDLOG("DoAccept error: %u", dwError);
			return false;
		}
	}
	return true;
}

boolean Router::DoConnect(Connection* pConnection, HANDLE hIoCompPort)
{
	//https://docs.microsoft.com/en-us/windows/win32/api/mswsock/nc-mswsock-lpfn_connectex
	STDLOG("");
	Socket& ConnectSocket = pConnection->m_ConnectSocket;
	ConnectSocket.m_s = CreateBoundTcpSocket(0);
	if (ConnectSocket.m_s == INVALID_SOCKET) 
	{
		Helpers::SysErrMessageBox("Create connect socket failed with error: %u\n", WSAGetLastError());
		return false;
	}

	// Associate the accept socket with the completion port
	HANDLE hCompPort2 = CreateIoCompletionPort((HANDLE)ConnectSocket.m_s, hIoCompPort, (u_long)0, 0);
	if (hCompPort2 == NULL) 
	{
		Helpers::SysErrMessageBox("DoConnect: CreateIoCompletionPort associate failed with error: %u\n", GetLastError());
		return false;
	}

	SOCKADDR_IN  server;
	memset(&server, 0, sizeof(server));
	server.sin_family = AF_INET;
	server.sin_port = htons(m_Route.remote_port);
	server.sin_addr.s_addr = inet_addr(m_Route.remote_addr.c_str());
	STDLOG("Connecting to: %s:%d\n", inet_ntoa(server.sin_addr), m_Route.remote_port);
	DWORD dwBytes = 0;
	BOOL bRetVal = wsock::lpfnConnectEx(
		ConnectSocket.m_s,
		(SOCKADDR*)&server, 
		sizeof(server),
		NULL,
		0,
		&dwBytes,
		ConnectSocket.GetOverlapped(IO_ACTION::CONNECT));

	if (bRetVal == FALSE) 
	{
		DWORD dwError = WSAGetLastError();
		if (dwError != ERROR_IO_PENDING)
		{
			STDLOG("DoConnect error: %u", dwError);
			return false;
		}
	}
	return true;
}

boolean Router::DoSslConnect(Connection* pConnection)
{
	STDLOG("");
	Socket& ConnectSocket = pConnection->m_ConnectSocket;

	// Create SSL object and attach the socket
	SSL* ssl = SSL_new(ssl_ctx);
	if(!pConnection->m_pRouter->GetRote()->sslHost.empty())
		SSL_set_tlsext_host_name(ssl, pConnection->m_pRouter->GetRote()->sslHost.c_str());
	SSL_set_fd(ssl, (int)ConnectSocket.m_s);

	if (SSL_connect(ssl) <= 0) {
		STDLOG("SSL connection failed");
		unsigned long err_code;
		if (err_code = ERR_peek_last_error()) {
			const char* err = ERR_lib_error_string(err_code);
			std::cerr << "OpenSSL error: " << err << std::endl;
		}
		return false;
	}

	pConnection->setSSL(ssl);
	return true;
}

boolean Router::DoSslRecv(Connection* pConnection, Socket* pSocket, HANDLE hIoCompPort)
{
	if (pConnection->sslReadThread()) {
		STDLOG("SSL async read in progress");
		pConnection->m_RefCount--;
		return false;
	}

	auto sslReadTask = [](Connection* pConnection, Socket* pSocket, HANDLE hIoCompPort)
	{
		int bytesTransferred = SSL_read(pConnection->getSSL(), pSocket->buf, pSocket->bufSize);
		if (bytesTransferred < 0)
			bytesTransferred = 0;
		if (!PostQueuedCompletionStatus(hIoCompPort, bytesTransferred, (int)IO_ACTION::RECV, pSocket->GetOverlapped(IO_ACTION::RECV))) {
			STDLOG("Failed to post event to IOCP. Error: %d", GetLastError());
		}
		pConnection->sslReadThread(nullptr);
	};

	pConnection->sslReadThread(new std::thread(sslReadTask, pConnection, pSocket, hIoCompPort));
	return true;
}

boolean Router::DoRecv(Connection* pConnection, Socket* pSocket, HANDLE hIoCompPort)
{
	STDLOG("Socket %d", pSocket->m_s);
	pConnection->m_RefCount++;
	if (pConnection->getSSL() && pConnection->IsConnectSocket(pSocket))
		return DoSslRecv(pConnection, pSocket, hIoCompPort);

	DWORD dwBytes = 0, dwFlags = 0;
	WSABUF wsabuf = { pSocket->bufSize, pSocket->buf };
	int Result = WSARecv(pSocket->m_s, &wsabuf, 1, &dwBytes, &dwFlags, pSocket->GetOverlapped(IO_ACTION::RECV), 0);

	if (Result == SOCKET_ERROR) 
	{
		DWORD dwError = WSAGetLastError();
		if (dwError != ERROR_IO_PENDING)
		{
			STDLOG("DoRecv error: %u", dwError);
			pConnection->m_RefCount--;
			return false;
		}
	}
	return true;
}

boolean Router::DoSslSend(Connection* pConnection, Socket* pSocket, DWORD dwNumberOfBytes, char* buf, HANDLE hIoCompPort)
{
	int bytesTransferred = SSL_write(pConnection->getSSL(), buf, dwNumberOfBytes);
	if (bytesTransferred != dwNumberOfBytes) {
		pConnection->m_RefCount--;
		return false;
	}

	if (!PostQueuedCompletionStatus(hIoCompPort, bytesTransferred, (int)IO_ACTION::SEND, pSocket->GetOverlapped(IO_ACTION::SEND))) {
		STDLOG("Failed to post event to IOCP. Error: %d", GetLastError());
		return false;
	}
	return true;
}

boolean Router::DoSend(Connection* pConnection, Socket* pSocket, DWORD dwNumberOfBytes, char* buf, HANDLE hIoCompPort)
{
	STDLOG("Socket %d dwNumberOfBytes-%d buf=%p", pSocket->m_s, dwNumberOfBytes, buf);
	pConnection->m_RefCount++;
	if (pConnection->getSSL() && pConnection->IsConnectSocket(pSocket))
		return DoSslSend(pConnection, pSocket, dwNumberOfBytes, buf, hIoCompPort);
	DWORD dwBytes = 0, dwFlags = 0;
	WSABUF wsabuf = { dwNumberOfBytes, buf };
	int Result = WSASend(pSocket->m_s, &wsabuf, 1, &dwBytes, dwFlags, pSocket->GetOverlapped(IO_ACTION::SEND), 0);

	if (Result == SOCKET_ERROR)
	{
		DWORD dwError = WSAGetLastError();
		if (dwError != ERROR_IO_PENDING)
		{
			STDLOG("DoSend error: %u", dwError);
			pConnection->m_RefCount--;
			return false;
		}
	}
	return true;
}

bool Router::HasConnection(Connection* pConnection) 
{
	for (auto& p : m_connections)
	{
		if (p.get() == pConnection)
			return true;
	}
	return false;
}
void Router::StopListening()
{
	closesocket(m_ListenSocket);
}

void Router::StopConnections()
{
	for (auto& p : m_connections)
	{
		p->Close(IO_ACTION::PROXY_STOP, ERROR_SOURCE::PROXY, __FUNCTION__, __LINE__, 0);
	}
}
