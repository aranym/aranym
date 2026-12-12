/*
 * download.cpp - download a file from the internet
 *
 * Copyright (c) 2026 ARAnyM developer team (see AUTHORS)
 *
 * This file is part of the ARAnyM project which builds a new and powerful
 * TOS/FreeMiNT compatible virtual machine running on almost any hardware.
 *
 * ARAnyM is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * ARAnyM is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with ARAnyM; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "sysdeps.h"
#include "host_filesys.h"

#ifdef __CYGWIN__

#include "win32_supp.h"
#include <sys/cygwin.h>

/*
 * Download url into filename with urlmon.dll, part of every Windows.
 */
bool HostFilesys::download(const char *url, const char *filename)
{
	typedef HRESULT (WINAPI *URLDownloadToFileW_t)(void *, LPCWSTR, LPCWSTR, DWORD, void *);
	HMODULE urlmon = LoadLibraryA("urlmon.dll");
	if (urlmon == NULL)
		return false;
	URLDownloadToFileW_t dl = (URLDownloadToFileW_t)GetProcAddress(urlmon, "URLDownloadToFileW");
	wchar_t *wurl = win32_utf8_to_widechar(url);
	wchar_t *wfile = (wchar_t *)cygwin_create_path(CCP_POSIX_TO_WIN_W, filename);
	bool ok = dl && wurl && wfile && dl(NULL, wurl, wfile, 0, NULL) == S_OK;
	free(wurl);
	free(wfile);
	FreeLibrary(urlmon);
	return ok;
}

#else

#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

/*
 * Download url into filename with curl, or wget if curl is not installed.
 */
bool HostFilesys::download(const char *url, const char *filename)
{
	const char *curl[] = { "curl", "-fsSL", "-o", filename, url, NULL };
	const char *wget[] = { "wget", "-q", "-O", filename, url, NULL };
	const char **cmds[] = { curl, wget };
	for (unsigned i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
		pid_t pid;
		int status;
		if (posix_spawnp(&pid, cmds[i][0], NULL, NULL, (char **)cmds[i], environ) == 0 &&
			waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0)
			return true;
	}
	return false;
}

#endif
