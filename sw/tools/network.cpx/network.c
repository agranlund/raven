/*********************************************************************/
/*                                                                   */
/*     Network configuration CPX for MiNT and MagiC                  */
/*                                                                   */
/*********************************************************************/
#include <mintbind.h>
#include <aes.h>
#include <stdio.h>
#include <string.h>

#include "cpxdata.h"

/*#define FAKE_OS OS_MINT*/

#define  FNAME_MINT  "c:\\mint\\network.inf"
#define  RNAME_MINT  "c:\\mint\\sys\\etc\\resolv.con"
#define  FNAME_MAGX  "c:\\gemsys\\magic\\start\\magx_rc.net"
#define  RNAME_MAGX  "c:\\gemsys\\magic\\etc\\resolv.con"


#ifndef FALSE
#define  FALSE       0
#define  TRUE        1
#endif

#define  MESSAGE     -1

#define  OS_TOS      0
#define  OS_MINT     1
#define  OS_MAGIC    2

#define  MODE_OFF    0
#define  MODE_STATIC 1
#define  MODE_DHCP   2

#define  BLOCK_BEGIN "# --- NETWORK.CPX begin"
#define  BLOCK_END   "# --- NETWORK.CPX end"

#define  T_ROOT      0
#define  T_MODE      1
#define  T_OFF       2
#define  T_STATIC    3
#define  T_DHCP      4
#define  T_IFACE     5
#define  T_ADDR      6
#define  T_MASK      7
#define  T_GW        8
#define  T_DNS1      9
#define  T_DNS2      10
#define  T_OK        11
#define  T_CANCEL    12
#define  NUM_OBS     13

static char mode[2];
static char iface[9];
static char addr[13];
static char mask[13];
static char gw[13];
static char dns1[13];
static char dns2[13];

static TEDINFO ted_iface = { iface, "Interface: ________", "XXXXXXXX", IBM, 0, TE_LEFT, 0x1180, 0, 0, 9, 20 };
static TEDINFO ted_addr  = { addr,  "Address:   ___.___.___.___", "999999999999", IBM, 0, TE_LEFT, 0x1180, 0, 0, 13, 27 };
static TEDINFO ted_mask  = { mask,  "Netmask:   ___.___.___.___", "999999999999", IBM, 0, TE_LEFT, 0x1180, 0, 0, 13, 27 };
static TEDINFO ted_gw    = { gw,    "Gateway:   ___.___.___.___", "999999999999", IBM, 0, TE_LEFT, 0x1180, 0, 0, 13, 27 };
static TEDINFO ted_dns1  = { dns1,  "DNS 1:     ___.___.___.___", "999999999999", IBM, 0, TE_LEFT, 0x1180, 0, 0, 13, 27 };
static TEDINFO ted_dns2  = { dns2,  "DNS 2:     ___.___.___.___", "999999999999", IBM, 0, TE_LEFT, 0x1180, 0, 0, 13, 27 };

static OBJECT tree[NUM_OBS] = {
	{ -1,  1, 12, G_BOX,    OF_NONE, OS_NORMAL, (long)0x1100L, 0, 0, 32, 11 },
	{  5,  2,  4, G_IBOX,   OF_NONE, OS_NORMAL, 0L, 2, 0x0800, 28, 1 },
	{  3, -1, -1, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, OS_SELECTED, (long)"Off", 0, 0, 8, 1 },
	{  4, -1, -1, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, OS_NORMAL, (long)"Static", 10, 0, 8, 1 },
	{  1, -1, -1, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, OS_NORMAL, (long)"DHCP", 20, 0, 8, 1 },
	{  6, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_iface, 3, 0x0802, 19, 1 },
	{  7, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_addr, 3, 0x0803, 26, 1 },
	{  8, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_mask, 3, 0x0804, 26, 1 },
	{  9, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_gw, 3, 0x0805, 26, 1 },
	{ 10, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_dns1, 3, 0x0806, 26, 1 },
	{ 11, -1, -1, G_FTEXT,  OF_EDITABLE, OS_NORMAL, (long)&ted_dns2, 3, 0x0807, 26, 1 },
	{ 12, -1, -1, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, OS_NORMAL, (long)"OK", 4, 0x0809, 8, 1 },
	{  0, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, OS_NORMAL, (long)"Cancel", 20, 0x0809, 8, 1 },
};

static XCPB *xcpb;
static int os_type;
static int net_mode = MODE_OFF;
static int tree_fixed = FALSE;
static const char *settings_file = NULL;
static const char *resolv_file = NULL;

typedef struct
{
	const char *key;
	char *buf;
	int size;
} SETTING;

static SETTING settings[] = {
	{ "#Mode: ",      mode,  (int)sizeof(mode) },
	{ "#Interface: ", iface, (int)sizeof(iface) },
	{ "#Address: ",   addr,  (int)sizeof(addr) },
	{ "#Netmask: ",   mask,  (int)sizeof(mask) },
	{ "#Gateway: ",   gw,    (int)sizeof(gw) },
	{ "#DNS1: ",      dns1,  (int)sizeof(dns1) },
	{ "#DNS2: ",      dns2,  (int)sizeof(dns2) },
};
#define  NUM_SETTINGS  (int)(sizeof(settings) / sizeof(settings[0]))

static char line[128];
static char rbuf[256];
static long rlen;
static long rpos;
static _WORD wfh;
static const char *eol;


static void read_cookies(void)
{
#ifdef FAKE_OS
	os_type = FAKE_OS;
#else
	long value;

	if ((*xcpb->getcookie)('MagX', &value))
		os_type = OS_MAGIC;
	else if ((*xcpb->getcookie)('MiNT', &value))
		os_type = OS_MINT;
	else
		os_type = OS_TOS;
#endif
}


static void read_defaults(void)
{
	net_mode = MODE_OFF;
	mode[0] = 0;
	strcpy(iface, "en0");
	addr[0] = 0;
	mask[0] = 0;
	gw[0] = 0;
	dns1[0] = 0;
	dns2[0] = 0;
}


static int starts_with(const char *str, const char *prefix)
{
	return strncmp(str, prefix, strlen(prefix)) == 0;
}


static int read_line(_WORD fh)
{
	int len = 0;
	char c;

	for (;;)
	{
		if (rpos >= rlen)
		{
			rlen = Fread(fh, sizeof(rbuf), rbuf);
			rpos = 0;
			if (rlen <= 0)
				break;
		}
		c = rbuf[rpos++];
		if (c == '\n')
			break;
		if (c != '\r' && len < (int)sizeof(line) - 1)
			line[len++] = c;
	}
	line[len] = 0;
	return len > 0 || rlen > 0;
}


static int read_settings(void)
{
	long ret;
	_WORD fh;
	int count;
	int in_block = FALSE;
	int found = FALSE;

	if (settings_file == NULL)
		return FALSE;
	ret = Fopen(settings_file, FO_READ);
	if (ret < 0)
		return FALSE;
	fh = (_WORD)ret;
	rlen = rpos = 0;

	read_defaults();
	while (read_line(fh))
	{
		if (!in_block)
		{
			if (starts_with(line, BLOCK_BEGIN))
				in_block = found = TRUE;
			continue;
		}
		if (starts_with(line, BLOCK_END))
			break;

		for (count = 0; count < NUM_SETTINGS; count++)
		{
			if (starts_with(line, settings[count].key))
			{
				strncpy(settings[count].buf, line + strlen(settings[count].key), settings[count].size - 1);
				settings[count].buf[settings[count].size - 1] = 0;
				break;
			}
		}
	}
	Fclose(fh);

	if (mode[0] >= '0' + MODE_OFF && mode[0] <= '0' + MODE_DHCP)
		net_mode = mode[0] - '0';
	return found;
}


static int has_digits(const char *str)
{
	return strpbrk(str, "0123456789") != NULL;
}


static void ip_string(char *dst, const char *src)
{
	int octet[4];
	int len = (int)strlen(src);
	int i, j, k;

	for (i = 0; i < 4; i++)
	{
		octet[i] = 0;
		for (j = 0; j < 3; j++)
		{
			k = i * 3 + j;
			if (k < len && src[k] >= '0' && src[k] <= '9')
				octet[i] = octet[i] * 10 + src[k] - '0';
		}
	}
	sprintf(dst, "%d.%d.%d.%d", octet[0], octet[1], octet[2], octet[3]);
}


static void put(const char *str)
{
	Fwrite(wfh, strlen(str), str);
}


static void put_commands(void)
{
	char ip[16];
	const char *exec = (os_type == OS_MINT) ? "exec u:/bin/" : "";

	if (iface[0] == 0)
		return;

	if (net_mode == MODE_STATIC && has_digits(addr))
	{
		ip_string(ip, addr);
		put(exec); put("ifconfig "); put(iface); put(" addr "); put(ip);
		if (has_digits(mask))
		{
			ip_string(ip, mask);
			put(" netmask "); put(ip);
		}
		put(" up"); put(eol);
		if (has_digits(gw))
		{
			ip_string(ip, gw);
			put(exec); put("route add default "); put(iface); put(" gw "); put(ip); put(eol);
		}
	} else if (net_mode == MODE_DHCP && os_type == OS_MINT)
	{
		put("exec u:/bin/dhclient "); put(iface);
		put(" -q -nw -lf /c/mint/sys/dhcp/lease -pf /c/mint/sys/dhcp/pid -sf /c/mint/sys/dhcp/script");
		put(eol);
	}
}


static void put_settings(void)
{
	int count;

	mode[0] = '0' + net_mode;
	mode[1] = 0;

	for (count = 0; count < NUM_SETTINGS; count++)
	{
		put(settings[count].key); put(settings[count].buf); put(eol);
	}
	put_commands();
}


static void put_resolv(void)
{
	char ip[16];

	if (net_mode != MODE_STATIC)
		return;
	if (has_digits(dns1))
	{
		ip_string(ip, dns1);
		put("nameserver "); put(ip); put(eol);
	}
	if (has_digits(dns2))
	{
		ip_string(ip, dns2);
		put("nameserver "); put(ip); put(eol);
	}
}


static int line_starts(const char *str, long avail, const char *prefix)
{
	long len = (long)strlen(prefix);

	return avail >= len && strncmp(str, prefix, (size_t)len) == 0;
}


static void find_block(const char *buf, long size, long *pre, long *post)
{
	long pos = 0;
	long next;

	*pre = *post = size;
	while (pos < size)
	{
		next = pos;
		while (next < size && buf[next] != '\n')
			next++;
		if (next < size)
			next++;

		if (*pre == size)
		{
			if (line_starts(buf + pos, size - pos, BLOCK_BEGIN))
				*pre = pos;
		} else if (line_starts(buf + pos, size - pos, BLOCK_END))
		{
			*post = next;
			return;
		}
		pos = next;
	}
}


static int write_block(const char *fname, void (*put_body)(void))
{
	long ret;
	long size = 0;
	long pre, post;
	char *buf = NULL;
	_WORD fh;

	if (fname == NULL)
		return FALSE;

	ret = Fopen(fname, FO_READ);
	if (ret >= 0)
	{
		fh = (_WORD)ret;
		size = Fseek(0L, fh, 2);
		Fseek(0L, fh, 0);
		if (size > 0)
		{
			buf = (char *)Malloc(size);
			if (buf == NULL || Fread(fh, size, buf) != size)
			{
				if (buf != NULL)
					Mfree(buf);
				Fclose(fh);
				return FALSE;
			}
		} else
		{
			size = 0;
		}
		Fclose(fh);
	}

	find_block(buf, size, &pre, &post);
	if (buf != NULL && memchr(buf, '\r', (size_t)size) != NULL)
		eol = "\r\n";
	else
		eol = (os_type == OS_MAGIC) ? "\r\n" : "\n";

	ret = Fcreate(fname, 0);
	if (ret >= 0)
	{
		wfh = (_WORD)ret;
		if (pre > 0)
		{
			Fwrite(wfh, pre, buf);
			if (buf[pre - 1] != '\n')
				put(eol);
		}
		put(BLOCK_BEGIN ", do not edit ---"); put(eol);
		(*put_body)();
		put(BLOCK_END " ---"); put(eol);
		if (post < size)
			Fwrite(wfh, size - post, buf + post);
		Fclose(wfh);
	}

	if (buf != NULL)
		Mfree(buf);
	return ret >= 0;
}


static int write_settings(void)
{
	if (!write_block(settings_file, put_settings))
		return FALSE;
	return write_block(resolv_file, put_resolv);
}


static void set_field(_WORD obj, int enable)
{
	if (enable)
	{
		tree[obj].ob_flags |= OF_EDITABLE;
		tree[obj].ob_state &= ~OS_DISABLED;
	} else
	{
		tree[obj].ob_flags &= ~OF_EDITABLE;
		tree[obj].ob_state |= OS_DISABLED;
	}
}


static void disable_button(_WORD obj)
{
	tree[obj].ob_flags &= ~(OF_SELECTABLE | OF_TOUCHEXIT);
	tree[obj].ob_state |= OS_DISABLED;
}


static void refresh_ui(int draw_flag)
{
	_WORD obj;
	_WORD x, y;
	int iface_on = net_mode != MODE_OFF;
	int ip_on = net_mode == MODE_STATIC;

	for (obj = T_OFF; obj <= T_DHCP; obj++)
	{
		if (obj - T_OFF == net_mode)
			tree[obj].ob_state |= OS_SELECTED;
		else
			tree[obj].ob_state &= ~OS_SELECTED;
	}

	set_field(T_IFACE, iface_on);
	for (obj = T_ADDR; obj <= T_DNS2; obj++)
		set_field(obj, ip_on);

	if (draw_flag)
	{
		objc_offset(tree, T_MODE, &x, &y);
		objc_draw(tree, T_ROOT, MAX_DEPTH, x - 3, y - 3,
			tree[T_MODE].ob_width + 6, tree[T_MODE].ob_height + 6);

		objc_offset(tree, T_IFACE, &x, &y);
		objc_draw(tree, T_ROOT, MAX_DEPTH, x, y, tree[T_ADDR].ob_width,
			tree[T_DNS2].ob_y + tree[T_DNS2].ob_height - tree[T_IFACE].ob_y);
	}
}


static _WORD __CDECL cpx_call(GRECT *wind)
{
	_WORD button;
	_WORD msg_buff[8];
	int abort_flg = FALSE;

	graf_mouse(ARROW, NULL);

	tree[T_ROOT].ob_x = wind->g_x;
	tree[T_ROOT].ob_y = wind->g_y;
	objc_draw(tree, T_ROOT, MAX_DEPTH, wind->g_x, wind->g_y, wind->g_w, wind->g_h);

	do
	{
		button = (*xcpb->Xform_do) (tree, (tree[T_IFACE].ob_flags & OF_EDITABLE) ? T_IFACE : 0, msg_buff);
		if (button > 0)
			button &= 0x7fff;
		switch (button)
		{
		case T_OFF:
		case T_STATIC:
		case T_DHCP:
			net_mode = button - T_OFF;
			refresh_ui(TRUE);
			break;
		case T_OK:
			if (os_type != OS_TOS)
			{
				if (write_settings())
					form_alert(1, "[1][You must reboot for these changes|to take effect.][ OK ]");
				else
					form_alert(1, "[3][Could not write the|network settings.][ OK ]");
			}
			abort_flg = TRUE;
			break;
		case T_CANCEL:
			abort_flg = TRUE;
			break;
		case MESSAGE:
			if (msg_buff[0] == WM_CLOSED || msg_buff[0] == AC_CLOSE)
				abort_flg = TRUE;
			break;
		}
		if (button == T_OK || button == T_CANCEL)
		{
			tree[button].ob_state &= ~OS_SELECTED;
			objc_draw(tree, button, MAX_DEPTH, wind->g_x, wind->g_y, wind->g_w, wind->g_h);
		}
	} while (!abort_flg);

	return FALSE;
}


static CPXINFO fkts = {
	cpx_call, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};


CPXINFO *__CDECL cpx_init(XCPB *para)
{
	int count;

	xcpb = para;
	if (xcpb->booting)
		return (CPXINFO *)1;

	if (!tree_fixed)
	{
		for (count = 0; count < NUM_OBS; count++)
			(*xcpb->rsh_obfix) (tree, count);
		tree_fixed = TRUE;
	}

	read_cookies();
	switch (os_type)
	{
	case OS_MAGIC:
		settings_file = FNAME_MAGX;
		resolv_file = RNAME_MAGX;
		disable_button(T_DHCP);
		break;
	case OS_MINT:
		settings_file = FNAME_MINT;
		resolv_file = RNAME_MINT;
		break;
	default:
		disable_button(T_STATIC);
		disable_button(T_DHCP);
		break;
	}
	if (!read_settings())
		read_defaults();
	refresh_ui(FALSE);

	return &fkts;
}
