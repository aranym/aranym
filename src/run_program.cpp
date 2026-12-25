/*
 * run_program.cpp - run an Atari program given on the command line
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

/*
 * The program, or the contents of the archive, are stored in an image of a
 * FAT12 floppy disk, together with a desktop configuration file that makes
 * the desktop start the program (EMUDESK.INF for EmuTOS, NEWDESK.INF for
 * TOS).
 */

#include "sysdeps.h"
#include "run_program.h"
#include "tools.h"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#ifdef HAVE_LIBZ
# include <zlib.h>
#endif

#define DEBUG 0
#include "debug.h"

typedef std::vector<uint8> Bytes;

/* More than that does not fit the largest floppy */
static const size_t MAX_CONTENTS = 32 * 1024 * 1024;

static unsigned get16(const uint8 *p) { return p[0] | (p[1] << 8); }
static uint32 get32(const uint8 *p) { return get16(p) | ((uint32)get16(p + 2) << 16); }
static void put16(uint8 *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8 *p, uint32 v) { put16(p, v); put16(p + 2, v >> 16); }

/*************************************************************************/
/* The files to be stored on the floppy */

struct Node
{
	std::string host_name;		// original name of a directory
	std::string name;			// 8.3 name
	bool is_dir;
	uint32 dostime;				// date in the upper 16 bits
	Bytes data;
	std::vector<Node *> children;

	Node(bool dir, uint32 time) : is_dir(dir), dostime(time) { }
	~Node()
	{
		for (size_t i = 0; i < children.size(); i++)
			delete children[i];
	}

	const Node *find(const std::string &n) const
	{
		for (size_t i = 0; i < children.size(); i++)
			if (children[i]->name == n)
				return children[i];
		return NULL;
	}

	void remove(const std::string &n)
	{
		for (size_t i = 0; i < children.size(); i++)
			if (children[i]->name == n) {
				delete children[i];
				children.erase(children.begin() + i);
				return;
			}
	}

	/* convert a name to 8.3 that does not exist in this directory yet */
	std::string uniqueName(const std::string &longname) const
	{
		std::string parts[2];
		size_t dot = longname.rfind('.');
		if (dot == 0)
			dot = std::string::npos;
		for (size_t i = 0; i < longname.size(); i++) {
			if (i == dot)
				continue;
			unsigned char c = longname[i];
			if (!isalnum(c) && !strchr("!#$%&'()-@^_{}~", c))
				c = '_';
			if (c >= 0x80)
				c = '_';
			parts[dot != std::string::npos && i > dot] += toupper(c);
		}
		std::string ext = parts[1].empty() ? "" : "." + parts[1].substr(0, 3);
		std::string result = parts[0].substr(0, 8) + ext;
		for (int i = 1; find(result); i++) {
			char tail[12];
			snprintf(tail, sizeof(tail), "~%d", i);
			result = parts[0].substr(0, 8 - strlen(tail)) + tail + ext;
		}
		return result;
	}

	Node *add(const std::string &longname, bool dir, uint32 time)
	{
		Node *node = new Node(dir, time);
		node->host_name = longname;
		node->name = uniqueName(longname);
		children.push_back(node);
		return node;
	}

	Node *subdir(const std::string &longname, uint32 time)
	{
		for (size_t i = 0; i < children.size(); i++)
			if (children[i]->is_dir && children[i]->host_name == longname)
				return children[i];
		return add(longname, true, time);
	}

private:
	Node(const Node &);
	Node &operator=(const Node &);
};

static uint32 dosTime(time_t t)
{
	struct tm *tm = localtime(&t);
	if (tm == NULL || tm->tm_year < 80)
		return (1 << 21) | (1 << 16);	// 1980/01/01
	return ((uint32)(tm->tm_year - 80) << 25) | ((tm->tm_mon + 1) << 21) | (tm->tm_mday << 16) |
		(tm->tm_hour << 11) | (tm->tm_min << 5) | (tm->tm_sec / 2);
}

static std::string extension(const std::string &name)
{
	size_t dot = name.rfind('.');
	std::string ext = dot == std::string::npos ? "" : name.substr(dot + 1);
	for (size_t i = 0; i < ext.size(); i++)
		ext[i] = toupper((unsigned char)ext[i]);
	return ext;
}

static bool isProgramName(const std::string &name)
{
	std::string ext = extension(name);
	return ext == "PRG" || ext == "APP" || ext == "TOS" || ext == "TTP" || ext == "GTP";
}

static bool isExecutable(const Bytes &data)
{
	return data.size() >= 28 && data[0] == 0x60 && data[1] == 0x1a;
}

static bool isFloppyImage(const std::string &name, const Bytes &data)
{
	std::string ext = extension(name);
	return (ext == "ST" || ext == "IMG" || ext == "IMA") &&
		data.size() >= 80 * 9 * 512 && data.size() % 512 == 0;
}

static std::string baseName(const std::string &path)
{
#if defined(_WIN32) || defined(__CYGWIN__)
	size_t slash = path.find_last_of("/\\");
#else
	size_t slash = path.rfind('/');
#endif
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

/*************************************************************************/
/* ZIP archive */

#ifdef HAVE_LIBZ

/* unpack 'size' bytes of raw deflate data */
static bool inflateData(const uint8 *packed, size_t packed_size, Bytes &data, size_t size)
{
	z_stream z;
	memset(&z, 0, sizeof(z));
	if (inflateInit2(&z, -MAX_WBITS) != Z_OK)
		return false;
	data.resize(size + 1);		// one more, to detect a wrong size
	z.next_in = (Bytef *)packed;
	z.avail_in = packed_size;
	z.next_out = &data[0];
	z.avail_out = data.size();
	int ret = inflate(&z, Z_FINISH);
	inflateEnd(&z);
	data.resize(size);
	return ret == Z_STREAM_END && z.total_out == size;
}

static bool unzip(const Bytes &zip, Node &root, std::string &error)
{
	error = "the ZIP archive is damaged";

	/* find the end of the central directory, a comment may follow it */
	size_t eocd = zip.size() - 22;
	while (get32(&zip[eocd]) != 0x06054b50) {
		if (eocd == 0 || zip.size() - eocd > 22 + 65535)
			return false;
		eocd--;
	}

	unsigned entries = get16(&zip[eocd + 10]);
	size_t pos = get32(&zip[eocd + 16]);
	size_t total = 0;
	for (unsigned i = 0; i < entries; i++) {
		if (pos > eocd || eocd - pos < 46 || get32(&zip[pos]) != 0x02014b50)
			return false;
		const uint8 *entry = &zip[pos];
		unsigned flags = get16(entry + 8);
		unsigned method = get16(entry + 10);
		uint32 time = get32(entry + 12);
		uint32 crc = get32(entry + 16);
		size_t packed = get32(entry + 20);
		size_t size = get32(entry + 24);
		size_t namelen = get16(entry + 28);
		size_t local = get32(entry + 42);
		if (eocd - pos - 46 < namelen)
			return false;
		std::string path((const char *)entry + 46, namelen);
		pos += 46 + namelen + get16(entry + 30) + get16(entry + 32);

		/* create the directories */
		Node *dir = &root;
		std::string name;
		int depth = 0;
		for (size_t c = 0; c < path.size(); c++) {
			if (path[c] != '/' && path[c] != '\\') {
				name += path[c];
				continue;
			}
			if (name == "__MACOSX")
				break;
			if (name != "" && name != "." && name != "..") {
				if (++depth > 16)
					return false;
				dir = dir->subdir(name, time);
			}
			name = "";
		}
		if (name == "" || name == "." || name == ".." || name == "__MACOSX" || name == ".DS_Store")
			continue;

		if (flags & 1) {
			error = "the ZIP archive is encrypted";
			return false;
		}
		if (method != 0 && method != 8) {
			error = "the ZIP archive uses an unsupported compression method";
			return false;
		}
		total += size;
		if (size > MAX_CONTENTS || total > MAX_CONTENTS) {
			error = "the contents of the ZIP archive are too big for a floppy";
			return false;
		}
		if (local > zip.size() || zip.size() - local < 30 || get32(&zip[local]) != 0x04034b50)
			return false;
		size_t start = local + 30 + get16(&zip[local + 26]) + get16(&zip[local + 28]);
		if (start > zip.size() || packed > zip.size() - start)
			return false;

		Node *node = dir->add(name, false, time);
		const uint8 *data = zip.data() + start;
		if (method == 0)
			node->data.assign(data, data + packed);
		else if (!inflateData(data, packed, node->data, size))
			return false;
		if (node->data.size() != size || crc32(0, node->data.data(), size) != crc)
			return false;
	}
	error = "";
	return true;
}

#else

static bool unzip(const Bytes &, Node &, std::string &error)
{
	error = "ZIP archives are not supported, ARAnyM was built without zlib";
	return false;
}

#endif /* HAVE_LIBZ */

/*************************************************************************/
/* Which program to start */

struct Candidate
{
	std::string path;
	std::string stem;
};

/* collect the programs at the given depth */
static void findPrograms(const Node &dir, const std::string &path, int depth, std::vector<Candidate> &found)
{
	for (size_t i = 0; i < dir.children.size(); i++) {
		const Node *node = dir.children[i];
		if (node->is_dir) {
			/* programs in the AUTO folder are started by the OS itself */
			if (depth > 0 && !(path == "A:\\" && node->name == "AUTO"))
				findPrograms(*node, path + node->name + "\\", depth - 1, found);
		} else if (depth == 0 && isProgramName(node->name) && isExecutable(node->data)) {
			Candidate c;
			c.path = path + node->name;
			c.stem = node->name.substr(0, node->name.rfind('.'));
			found.push_back(c);
		}
	}
}

/*
 * Choose the program closest to the root. If there are more of them, choose
 * the one named like the archive. Returns "" if it is not clear.
 */
static std::string chooseProgram(const Node &root, const std::string &archive)
{
	for (int depth = 0; depth < 8; depth++) {
		std::vector<Candidate> found;
		findPrograms(root, "A:\\", depth, found);
		if (found.size() == 1)
			return found[0].path;
		if (found.size() > 1) {
			std::string name = Node(true, 0).uniqueName(archive);
			name = name.substr(0, name.rfind('.'));
			std::string match;
			for (size_t i = 0; i < found.size(); i++)
				if (found[i].stem == name)
					match = match.empty() ? found[i].path : "?";
			return match == "?" ? "" : match;
		}
	}
	return "";
}

/* if there is just a floppy image in the archive, return it */
static const Node *findFloppyImage(const Node &dir, int &count)
{
	const Node *found = NULL;
	for (size_t i = 0; i < dir.children.size(); i++) {
		const Node *node = dir.children[i];
		const Node *image = NULL;
		if (node->is_dir)
			image = findFloppyImage(*node, count);
		else if (isFloppyImage(node->name, node->data)) {
			image = node;
			count++;
		}
		if (found == NULL)
			found = image;
	}
	return found;
}

static void addDesktopFile(Node &root, const char *name, const std::string &inf, uint32 time)
{
	root.remove(name);
	root.add(name, false, time)->data.assign(inf.begin(), inf.end());
}

/*
 * Make the desktop start the program, or open a window with the floppy.
 * EmuTOS keeps the video mode if there is no #E line, TOS does not.
 */
static void addDesktopFiles(Node &root, const std::string &program, unsigned video_mode, uint32 time)
{
	std::string start;
	if (!program.empty()) {
		std::string ext = extension(program);
		bool gem = ext != "TOS" && ext != "TTP";
		start = std::string("#Z ") + (gem ? "01 " : "00 ") + program + "@\r\n";
	}
	std::string window = std::string("#W 00 00 02 02 3C 0F 00 ") + (program.empty() ? "A:\\*.*" : "") + "@\r\n";

	/* the rest are the defaults of EmuTOS, which adds the drives itself */
	addDesktopFile(root, "EMUDESK.INF", "#R 02\r\n" + start +
		"#Q 41 40 43 40 43 40\r\n" +
		window +
		"#F FF 07 @ *.*@\r\n"
		"#N FF 07 @ *.*@\r\n"
		"#D FF 02 @ *.*@\r\n"
		"#Y 06 FF *.GTP@ @\r\n"
		"#G 06 FF *.APP@ @\r\n"
		"#G 06 FF *.PRG@ @\r\n"
		"#P 06 FF *.TTP@ @\r\n"
		"#F 06 FF *.TOS@ @\r\n", time);

	char video[40];
	snprintf(video, sizeof(video), "#E 18 03 00 06 %02X %02X 00 00 00 00 \r\n", (video_mode >> 8) & 0xff, video_mode & 0xff);

	/* see atari/newdesk.inf */
	addDesktopFile(root, "NEWDESK.INF", start +
		"#a000000\r\n"
		"#b000000\r\n"
		"#c7770007000600070055200505552220770557075055507703111103\r\n"
		"#d                                             \r\n"
		"#K 4F 53 4C 00 46 42 43 57 45 58 00 00 00 00 00 00 00 00 00 00 00 00 00 52 00 00 4D 56 00 00 00 @\r\n" +
		video +
		"#Q 41 70 73 70 7D 70 \r\n" +
		window +
		"#N FF 04 000 @ *.*@ @ \r\n"
		"#D FF 01 000 @ *.*@ @ \r\n"
		"#G 03 FF 000 *.APP@ @ @ \r\n"
		"#G 03 FF 000 *.PRG@ @ @ \r\n"
		"#Y 03 FF 000 *.GTP@ @ @ \r\n"
		"#P 03 FF 000 *.TTP@ @ @ \r\n"
		"#F 03 04 000 *.TOS@ @ @ \r\n"
		"#M 00 01 00 FF C HARD DISK@ @ \r\n"
		"#M 00 00 00 FF A FLOPPY DISK@ @ \r\n"
		"#T 00 07 02 FF   TRASH@ @ \r\n", time);
}

/*************************************************************************/
/* FAT12 floppy image */

class Floppy
{
	static const int SECTOR = 512;
	static const int TRACKS = 80;
	static const int SIDES = 2;

	Bytes image;
	size_t fat, fat_size, root, data, cluster_size;
	unsigned clusters, next_cluster, root_entries;

	static size_t roundUp(size_t value, size_t unit) { return (value + unit - 1) / unit; }

	static size_t entriesSize(const Node &dir, bool is_root)
	{
		return (dir.children.size() + (is_root ? 0 : 2)) * 32;
	}

	/* clusters needed by everything in the directory */
	size_t needed(const Node &dir) const
	{
		size_t sum = 0;
		for (size_t i = 0; i < dir.children.size(); i++) {
			const Node *node = dir.children[i];
			if (node->is_dir)
				sum += roundUp(entriesSize(*node, false), cluster_size) + needed(*node);
			else
				sum += roundUp(node->data.size(), cluster_size);
		}
		return sum;
	}

	void layout(int spt, int spc, const Node &dir)
	{
		size_t sectors = spt * SIDES * TRACKS;
		cluster_size = spc * SECTOR;
		root_entries = roundUp(dir.children.size() + 32, 16) * 16;
		if (root_entries > 512)
			root_entries = roundUp(dir.children.size() + 1, 16) * 16;
		if (root_entries < 224)
			root_entries = 224;
		size_t root_sectors = root_entries * 32 / SECTOR;
		fat_size = roundUp((sectors / spc + 2) * 3 / 2 + 1, SECTOR);
		fat = SECTOR;
		root = fat + 2 * fat_size * SECTOR;
		data = root + root_sectors * SECTOR;
		clusters = data / SECTOR < sectors ? (sectors - data / SECTOR) / spc : 0;
	}

	void setFat(unsigned cluster, unsigned value)
	{
		for (int copy = 0; copy < 2; copy++) {
			uint8 *p = &image[fat + copy * fat_size * SECTOR + cluster * 3 / 2];
			unsigned v = get16(p);
			put16(p, cluster & 1 ? (v & 0x000f) | (value << 4) : (v & 0xf000) | value);
		}
	}

	/* allocate consecutive clusters, returns the first one */
	unsigned allocate(size_t size)
	{
		unsigned count = roundUp(size, cluster_size);
		if (count == 0)
			return 0;
		unsigned first = next_cluster;
		for (unsigned i = 0; i < count; i++)
			setFat(first + i, i + 1 < count ? first + i + 1 : 0xfff);
		next_cluster += count;
		return first;
	}

	uint8 *clusterData(unsigned cluster) { return &image[data + (cluster - 2) * cluster_size]; }

	static void writeEntry(uint8 *entry, const std::string &name, int attr, uint32 time, unsigned cluster, uint32 size)
	{
		memset(entry, ' ', 11);
		if (name[0] == '.') {
			memcpy(entry, name.data(), name.size());
		} else {
			size_t dot = name.find('.');
			memcpy(entry, name.data(), dot == std::string::npos ? name.size() : dot);
			if (dot != std::string::npos)
				memcpy(entry + 8, name.data() + dot + 1, name.size() - dot - 1);
		}
		entry[11] = attr;
		put32(entry + 22, time);
		put16(entry + 26, cluster);
		put32(entry + 28, size);
	}

	void writeDir(const Node &dir, uint8 *entries, unsigned cluster, unsigned parent)
	{
		if (cluster) {
			writeEntry(entries, ".", 0x10, dir.dostime, cluster, 0);
			writeEntry(entries + 32, "..", 0x10, dir.dostime, parent, 0);
			entries += 64;
		}
		for (size_t i = 0; i < dir.children.size(); i++, entries += 32) {
			const Node *node = dir.children[i];
			unsigned first = allocate(node->is_dir ? entriesSize(*node, false) : node->data.size());
			writeEntry(entries, node->name, node->is_dir ? 0x10 : 0, node->dostime, first, node->data.size());
			if (node->is_dir)
				writeDir(*node, clusterData(first), first, cluster);
			else if (first)
				memcpy(clusterData(first), &node->data[0], node->data.size());
		}
	}

public:
	const Bytes &getImage() const { return image; }

	/* false if the files don't fit even the largest floppy */
	bool build(const Node &dir)
	{
		/*
		 * HD and ED floppy, and then larger ones that never existed. The
		 * number of sectors per track is limited by the sector register, the
		 * cluster size keeps the number of clusters within FAT12.
		 */
		static const struct { int spt, spc; } formats[] = {
			{ 18, 2 }, { 36, 2 }, { 72, 4 }, { 144, 8 }, { 252, 16 }
		};
		unsigned f;
		for (f = 0; f < sizeof(formats) / sizeof(formats[0]); f++) {
			layout(formats[f].spt, formats[f].spc, dir);
			if (root_entries > 0xffff)
				return false;
			/* leave some space for the program's own files */
			if (needed(dir) + 64 * 1024 / cluster_size <= clusters)
				break;
		}
		if (f == sizeof(formats) / sizeof(formats[0]))
			return false;

		image.assign((size_t)formats[f].spt * SIDES * TRACKS * SECTOR, 0);
		next_cluster = 2;

		uint8 *boot = &image[0];
		uint32 serial = (uint32)time(NULL);
		memcpy(boot + 2, "ARAnyM", 6);
		boot[8] = serial;
		boot[9] = serial >> 8;
		boot[10] = serial >> 16;
		put16(boot + 11, SECTOR);
		boot[13] = formats[f].spc;
		put16(boot + 14, 1);				// reserved sectors
		boot[16] = 2;						// FATs
		put16(boot + 17, root_entries);
		put16(boot + 19, image.size() / SECTOR);
		boot[21] = 0xf0;					// media descriptor
		put16(boot + 22, fat_size);
		put16(boot + 24, formats[f].spt);
		put16(boot + 26, SIDES);
		/* big-endian sum of words 0x1234 would make it executable */
		unsigned sum = 0;
		for (int i = 0; i < SECTOR; i += 2)
			sum += (boot[i] << 8) | boot[i + 1];
		if ((sum & 0xffff) == 0x1234)
			boot[SECTOR - 1] = 1;

		setFat(0, 0xff0);
		setFat(1, 0xfff);
		writeDir(dir, &image[root], 0, 0);
		return true;
	}
};

/*************************************************************************/

static bool readFile(const std::string &path, Bytes &data, std::string &error)
{
	struct stat st;
	if (stat(path.c_str(), &st) != 0) {
		error = strerror(errno);
		return false;
	}
	if (!S_ISREG(st.st_mode)) {
		error = "not a file";
		return false;
	}
	if ((size_t)st.st_size > MAX_CONTENTS) {
		error = "the file is too big for a floppy";
		return false;
	}
	FILE *f = fopen(path.c_str(), "rb");
	if (f == NULL) {
		error = strerror(errno);
		return false;
	}
	data.resize(st.st_size);
	bool ok = data.empty() || fread(&data[0], data.size(), 1, f) == 1;
	fclose(f);
	if (!ok)
		error = "read error";
	return ok;
}

static char temp_image[1024];

static void deleteTempImage(void)
{
	unlink(temp_image);
}

static std::string writeTempImage(const Bytes &image, std::string &error)
{
	const char *tmp = getenv("TMPDIR");
	if (tmp == NULL) tmp = getenv("TEMP");
	if (tmp == NULL) tmp = "/tmp";
	snprintf(temp_image, sizeof(temp_image), "%s/aranym-XXXXXX", tmp);
	int fd = mkstemp(temp_image);
	if (fd < 0) {
		error = std::string("cannot create ") + temp_image + ": " + strerror(errno);
		return "";
	}
	atexit(deleteTempImage);
	FILE *f = fdopen(fd, "wb");
	bool ok = f != NULL && fwrite(&image[0], image.size(), 1, f) == 1;
	if (f == NULL)
		close(fd);
	else if (fclose(f) != 0)
		ok = false;
	if (!ok) {
		error = std::string("cannot write ") + temp_image;
		return "";
	}
	return temp_image;
}

std::string prepareProgramFloppy(const char *filename, unsigned video_mode, std::string &error)
{
	std::string path = filename;
	std::string name = baseName(path);
	Bytes data;
	if (!readFile(path, data, error))
		return "";

	if (isFloppyImage(name, data))
		return path;

	uint32 now = dosTime(time(NULL));
	Node root(true, now);
	std::string program;

	if (data.size() >= 22 && get32(&data[0]) == 0x04034b50) {
		if (!unzip(data, root, error))
			return "";
		program = chooseProgram(root, name);
		if (program.empty()) {
			int count = 0;
			const Node *image = findFloppyImage(root, count);
			if (count == 1)
				return writeTempImage(image->data, error);
			infoprint("Don't know which program in '%s' to run, choose one on drive A:", filename);
		}
	} else if (isExecutable(data)) {
		struct stat st;
		uint32 time = stat(filename, &st) == 0 ? dosTime(st.st_mtime) : now;
		Node *node = root.add(isProgramName(name) ? name : name + ".PRG", false, time);
		node->data.swap(data);
		program = "A:\\" + node->name;

		/* the resource file of a GEM program is needed, too */
		static const char *const ext[] = { ".rsc", ".RSC" };
		size_t dot = path.rfind('.');
		if (isProgramName(name))
			for (int i = 0; i < 2; i++) {
				std::string rsc = path.substr(0, dot) + ext[i];
				std::string ignored;
				Bytes rsc_data;
				if (readFile(rsc, rsc_data, ignored)) {
					root.add(baseName(rsc), false, time)->data.swap(rsc_data);
					break;
				}
			}
	} else {
		error = "not an Atari program, ZIP archive or floppy image";
		return "";
	}

	addDesktopFiles(root, program, video_mode, now);

	Floppy floppy;
	if (!floppy.build(root)) {
		error = "the files don't fit on a floppy";
		return "";
	}
	if (!program.empty())
		infoprint("Running %s from '%s'", program.c_str(), filename);
	return writeTempImage(floppy.getImage(), error);
}

/*
vim:ts=4:sw=4:
*/
