/*
	Host filesystem

	ARAnyM (C) 2005 Patrice Mandin

	This program is free software; you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation; either version 2 of the License, or
	(at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, write to the Free Software
	Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#ifndef HOSTFILESYS_H
#define HOSTFILESYS_H

/*--- Class ---*/

class HostFilesys {
	public:
		/* Return user's home folder */
		static char *getHomeFolder(char *buffer, unsigned int bufsize);

		/* Return ARAnyM configuration folder */
		static char *getConfFolder(char *buffer, unsigned int bufsize);

		/* Return ARAnyM data folder */
		static char *getDataFolder(char *buffer, unsigned int bufsize);

                /* Create a folder */
                static int makeDir(char *filename, int perm = 0755);

		/* Download url into filename, return true on success */
		static bool download(const char *url, const char *filename);
};

#endif /* HOSTFILESYS_H */
