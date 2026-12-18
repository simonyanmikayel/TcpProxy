// TcpProxy.cpp : Defines the entry point for the application.
//

#include "stdafx.h"
#include "resource.h"
#include "Helpers.h"
#include "wsock.h"
#include "MainFrame.h"

SSL_CTX* ssl_ctx = nullptr;

void cleanup_openssl() {
	EVP_cleanup();
}

void create_context() {
	const SSL_METHOD* method = SSLv23_client_method();
	ssl_ctx = SSL_CTX_new(method);
	if (!ssl_ctx) {
		std::cerr << "Unable to create SSL context\n";
		ERR_print_errors_fp(stderr);
		Helpers::ErrMessageBox("Unable to create SSL context");
		exit(EXIT_FAILURE);
	}
}

void configure_context() {
	SSL_CTX_set_verify(ssl_ctx, SSL_VERIFY_NONE, nullptr);
	//SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
	//SSL_CTX_set_verify_depth(ctx, 4);
	//if (!SSL_CTX_load_verify_locations(ctx, "c:\\TMS\\ca_certs\\qr.pem", nullptr)) {
	//    std::cerr << "Failed to load CA certificate\n";
	//    ERR_print_errors_fp(stderr);
	//    exit(EXIT_FAILURE);
	//}
}

void initialize_openssl() {
	SSL_load_error_strings();
	OpenSSL_add_ssl_algorithms();
	create_context();
	configure_context();
}

CAppModule _Module;

int Run(LPTSTR /*lpstrCmdLine*/ = NULL, int nCmdShow = SW_SHOWDEFAULT)
{
	CMessageLoop theLoop;
	_Module.AddMessageLoop(&theLoop);

	gMainFrame = new CMainFrame;

	if (gMainFrame->CreateEx() == NULL)
	{
		ATLTRACE(_T("Main window creation failed!\n"));
		return 0;
	}
	gMainFrame->ShowWindow(nCmdShow);

	int nRet = theLoop.Run();

	delete gMainFrame;

	_Module.RemoveMessageLoop();
	return nRet;
}

int WINAPI _tWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, LPTSTR lpstrCmdLine, int nCmdShow)
{
	//stdlog("hi\n");

	HRESULT hRes = ::CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	ATLASSERT(SUCCEEDED(hRes));

	if (!wsock::Startup())
	{
		Helpers::SysErrMessageBox(TEXT("Failed to startup winsock"));
		return 1;
	}
	if (!wsock::InitExtensions())
	{
		Helpers::SysErrMessageBox(TEXT("Failed to initialize winsock.\nThis app requires Windows 8.1 and later."));
		wsock::Cleanup();
		return 1;
	}

	initialize_openssl();

	// this resolves ATL window thunking problem when Microsoft Layer for Unicode (MSLU) is used
	::DefWindowProc(NULL, 0, 0, 0L);

	AtlInitCommonControls(ICC_COOL_CLASSES | ICC_BAR_CLASSES);	// add flags to support other controls
	//HINSTANCE hInstRich = ::LoadLibrary(CRichEditCtrl::GetLibraryName());
	//ATLASSERT(hInstRich != NULL);
	hRes = _Module.Init(NULL, hInstance);
	ATLASSERT(SUCCEEDED(hRes));

	int nRet = Run(lpstrCmdLine, nCmdShow);

	SSL_CTX_free(ssl_ctx);
	cleanup_openssl();

	wsock::Cleanup();
	_Module.Term();
	::CoUninitialize();

	return nRet;
}
