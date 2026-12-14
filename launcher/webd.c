/* xumm "Add games" server: `xumm-launcher --webd PIN` (included by xumm-launcher.c).
 *
 * Runs only while the console shows Settings > Add games. A phone or PC on the same
 * Wi-Fi opens http://<console>/ (web/index.html) and sends files straight onto the card:
 *   GET  /                      the page (WEBROOT/index.html)
 *   GET  /api/hello             200 if the X-Pin header matches the code on the screen
 *   GET  /api/info              free space + the system folders
 *   GET  /api/list?path=games/psp
 *   PUT  /api/put?path=games/psp/x.iso   body = the file (written as .part, then renamed)
 *   POST /api/mkdir?path=...    POST /api/del?path=...  (a file or an empty folder)
 *   GET  /api/get?path=...[&view=1]   download one file (view: shown in the browser)
 *   GET  /api/zip?what=saves|states|screenshots|all   everything of that kind in one .zip
 * Every /api call needs the 4-digit code (X-Pin header, or pin= for plain download
 * links); a wrong code costs a 1 s wait (30 s after 5 misses).
 * games/, bios/ and music/ on the boot card can be changed; mochi/saves, mochi/states and
 * mochi/screenshots can only be listed and downloaded ("..", hidden names refused).
 * Progress for the console screen goes to /tmp/xumm-web-status:
 *   "R <bytes done> <bytes total> <name>" while receiving, "D <files so far> <name>" after. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/time.h>

#ifndef WEBROOT
#define WEBROOT "/usr/share/xumm/web"
#endif
#ifndef WEB_CARD
#define WEB_CARD "/media/sd1"
#endif
#define WEB_STATUS "/tmp/xumm-web-status"
#ifndef WEB_AREA                 /* the Mochi card's games area (exFAT), when startup.sh made one */
#define WEB_AREA "/media/sd3"
#endif
static int web_area_on(void) {   /* games/ and music/ go there: it is the big part of the card */
  FILE *f = fopen("/proc/mounts", "r"); char l[600], d[256], m[256]; int on = 0;
  while (f && !on && fgets(l, sizeof l, f)) on = sscanf(l, "%255s %255s", d, m) == 2 && !strcmp(m, WEB_AREA);
  if (f) fclose(f);
  return on;
}
static const char *web_base(const char *path) {       /* which card part a full path is on */
  size_t la = strlen(WEB_AREA);
  return !strncmp(path, WEB_AREA, la) && path[la] == '/' ? WEB_AREA : WEB_CARD;
}

static const char *wd_pin;
static int web_files;                      /* files received since start */

static void web_send(int c, int code, const char *type, const char *body, long len) {
  const char *msg = code == 200 ? "OK" : code == 400 ? "Bad Request" : code == 403 ? "Forbidden" :
                    code == 404 ? "Not Found" : code == 409 ? "Conflict" : code == 413 ? "Too Large" :
                    code == 507 ? "Insufficient Storage" : "Error";
  char h[300];
  if (len < 0) len = body ? (long)strlen(body) : 0;
  int n = snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n\r\n", code, msg, type, len);
  if (write(c, h, n) < 0) return;
  for (long off = 0; off < len;) {
    ssize_t w = write(c, body + off, len - off);
    if (w <= 0) return;
    off += w;
  }
}
static void web_json(int c, int code, const char *body) { web_send(c, code, "application/json", body, -1); }
static void web_err(int c, int code, const char *why) {
  char b[300]; snprintf(b, sizeof b, "{\"ok\":false,\"error\":\"%s\"}", why); web_json(c, code, b);
}

/* query value, %-decoded ("path=games%2Fpsp" -> "games/psp") */
static int web_arg(const char *q, const char *key, char *out, size_t n) {
  size_t kl = strlen(key);
  for (const char *p = q; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
    if (strncmp(p, key, kl) || p[kl] != '=') continue;
    size_t j = 0;
    for (p += kl + 1; *p && *p != '&' && j + 1 < n; p++) {
      if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
        char hx[3] = {p[1], p[2], 0}; out[j++] = (char)strtol(hx, NULL, 16); p += 2;
      } else out[j++] = *p == '+' ? ' ' : *p;
    }
    out[j] = 0;
    return 1;
  }
  return 0;
}

/* "games/psp/x.iso" -> WEB_CARD "/games/psp/x.iso"; games/ and bios/, and (ro: reading
 * only) mochi/saves, mochi/states, mochi/screenshots - no tricks */
static int seg_is(const char *seg, size_t l, const char *name) { return l == strlen(name) && !strncmp(seg, name, l); }
static int web_path_ex(const char *rel, char *out, size_t n, int ro) {
  if (!*rel || rel[0] == '/' || strlen(rel) > 400) return 0;
  const char *seg = rel;
  int mochi = 0, big = 0;
  for (int k = 0;; k++) {
    const char *e = strchr(seg, '/');
    size_t l = e ? (size_t)(e - seg) : strlen(seg);
    if (!l || seg[0] == '.') return 0;                       /* "", ".", "..", hidden */
    for (size_t i = 0; i < l; i++) {
      unsigned char ch = (unsigned char)seg[i];
      if (ch < 32 || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' ||
          ch == '>' || ch == '|') return 0;
    }
    if (k == 0) {
      mochi = ro && seg_is(seg, l, "mochi");
      big = seg_is(seg, l, "games") || seg_is(seg, l, "music");
      if (!mochi && !seg_is(seg, l, "games") && !seg_is(seg, l, "bios") && !seg_is(seg, l, "music")) return 0;
    }
    if (k == 1 && mochi && !seg_is(seg, l, "saves") && !seg_is(seg, l, "states") && !seg_is(seg, l, "screenshots")) return 0;
    if (!e) { if (mochi && k == 0) return 0; break; }       /* not mochi/ itself */
    seg = e + 1;
  }
  snprintf(out, n, "%s/%s", big && web_area_on() ? WEB_AREA : WEB_CARD, rel);
  return 1;
}
static int web_path(const char *rel, char *out, size_t n) { return web_path_ex(rel, out, n, 0); }
static void web_mkdirs(const char *path) {            /* mkdir -p of the parent folders */
  char p[600]; snprintf(p, sizeof p, "%s", path);
  for (char *s = p + strlen(web_base(p)) + 1; (s = strchr(s, '/')); s++) { *s = 0; mkdir(p, 0755); *s = '/'; }
}
static void json_str(FILE *f, const char *s) {
  fputc('"', f);
  for (; *s; s++) {
    unsigned char ch = (unsigned char)*s;
    if (ch == '"' || ch == '\\') fprintf(f, "\\%c", ch);
    else if (ch < 32) fprintf(f, "\\u%04x", ch);
    else fputc(ch, f);
  }
  fputc('"', f);
}
static void web_status(const char *fmt, ...) {
  FILE *f = fopen(WEB_STATUS ".tmp", "w");
  if (!f) return;
  va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
  fclose(f);
  rename(WEB_STATUS ".tmp", WEB_STATUS);
}

static void web_info(int c) {
  struct statvfs v; unsigned long long fr = 0, tot = 0;
  if (!statvfs(web_area_on() ? WEB_AREA : WEB_CARD, &v)) { fr = (unsigned long long)v.f_bavail * v.f_frsize; tot = (unsigned long long)v.f_blocks * v.f_frsize; }
  char *buf = NULL; size_t len = 0;
  FILE *f = open_memstream(&buf, &len);
  if (!f) { web_err(c, 500, "memory"); return; }
  fprintf(f, "{\"ok\":true,\"free\":%llu,\"total\":%llu,\"systems\":[", fr, tot);
  for (int s = 0; s < NSYS; s++) {
    fprintf(f, "%s[", s ? "," : ""); json_str(f, SYSTEMS[s].sys); fputc(',', f); json_str(f, SYSTEMS[s].label);
    fputc(',', f); json_str(f, SYSTEMS[s].bios ? SYSTEMS[s].bios : ""); fputc(']', f);
  }
  fputs("]}", f);
  fclose(f);
  web_json(c, 200, buf);
  free(buf);
}
static void web_list(int c, const char *rel) {
  char p[600];
  if (!web_path_ex(rel, p, sizeof p, 1)) { web_err(c, 400, "bad path"); return; }
  DIR *d = opendir(p);
  if (!d) { web_json(c, 200, "{\"ok\":true,\"items\":[]}"); return; }
  char *buf = NULL; size_t len = 0;
  FILE *f = open_memstream(&buf, &len);
  if (!f) { closedir(d); web_err(c, 500, "memory"); return; }
  fputs("{\"ok\":true,\"items\":[", f);
  struct dirent *e; int n = 0;
  while ((e = readdir(d)) && n < 3000) {
    if (e->d_name[0] == '.') continue;
    char q[900]; struct stat st;
    snprintf(q, sizeof q, "%s/%s", p, e->d_name);
    if (stat(q, &st)) continue;
    fprintf(f, "%s{\"n\":", n++ ? "," : ""); json_str(f, e->d_name);
    fprintf(f, ",\"d\":%d,\"s\":%lld}", S_ISDIR(st.st_mode) ? 1 : 0, (long long)st.st_size);
  }
  closedir(d);
  fputs("]}", f);
  fclose(f);
  web_json(c, 200, buf);
  free(buf);
}
/* body -> <path>.part -> <path>; `have` bytes of it already came with the headers */
static void web_put(int c, const char *rel, long long size, const char *have, size_t nhave) {
  char p[600], part[620];
  if (!web_path(rel, p, sizeof p) || !strchr(rel, '/')) { web_err(c, 400, "bad path"); return; }
  if (size < 0) { web_err(c, 400, "no length"); return; }
  const char *base = web_base(p);                       /* the games area is exFAT: no 4 GB limit */
  if (strcmp(base, WEB_AREA) && size >= 4294967295LL) {
    web_err(c, 413, "Files over 4 GB don't fit the card's FAT32 - use .cso or .chd"); return;
  }
  struct statvfs v;
  if (!statvfs(base, &v) && (unsigned long long)size + (8 << 20) > (unsigned long long)v.f_bavail * v.f_frsize) {
    web_err(c, 507, "The card is full"); return;
  }
  web_mkdirs(p);
  snprintf(part, sizeof part, "%s.part", p);
  int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) { web_err(c, 500, "can't create the file"); return; }
  const char *name = strrchr(rel, '/') + 1;
  long long done = 0; int ok = 1; long long shown = 0;
  static char buf[1 << 18];
  if (nhave > (size_t)size) nhave = (size_t)size;
  if (nhave && write(fd, have, nhave) != (ssize_t)nhave) ok = 0;
  done = (long long)nhave;
  while (ok && done < size) {
    size_t want = size - done < (long long)sizeof buf ? (size_t)(size - done) : sizeof buf;
    ssize_t r = read(c, buf, want);
    if (r <= 0) { ok = 0; break; }                       /* phone left / timeout */
    if (write(fd, buf, r) != r) { ok = 0; break; }
    done += r;
    struct timeval tv; gettimeofday(&tv, NULL);
    long long ms = (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
    if (ms - shown > 250) { shown = ms; web_status("R %lld %lld %s\n", done, size, name); }
  }
  if (ok && fsync(fd)) ok = 0;
  close(fd);
  if (!ok || rename(part, p)) {
    unlink(part);
    web_status("D %d %s\n", web_files, "");
    web_err(c, 500, "The copy stopped before the end");
    return;
  }
  web_files++;
  web_status("D %d %s\n", web_files, name);
  web_json(c, 200, "{\"ok\":true}");
}

static int web_write(int c, const void *b, size_t n) {
  for (size_t off = 0; off < n;) {
    ssize_t w = write(c, (const char *)b + off, n - off);
    if (w <= 0) return -1;
    off += (size_t)w;
  }
  return 0;
}
/* response head for a file; the name both plain (ASCII) and as RFC 5987 UTF-8 */
static int web_file_head(int c, const char *type, long long len, const char *name, int view) {
  char plain[200], enc[700]; size_t j = 0, k = 0;
  for (const unsigned char *p = (const unsigned char *)name; *p && j + 1 < sizeof plain; p++)
    plain[j++] = *p < 32 || *p > 126 || *p == '"' || *p == '\\' ? '_' : (char)*p;
  plain[j] = 0;
  for (const unsigned char *p = (const unsigned char *)name; *p && k + 4 < sizeof enc; p++)
    if (isalnum(*p) || strchr("-._~", *p)) enc[k++] = (char)*p;
    else k += (size_t)snprintf(enc + k, sizeof enc - k, "%%%02X", *p);
  enc[k] = 0;
  char h[1200];
  int n = snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\n"
                   "Content-Disposition: %s; filename=\"%s\"; filename*=UTF-8''%s\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                   type, len, view ? "inline" : "attachment", plain, enc);
  return web_write(c, h, (size_t)n);
}
static const char *web_type(const char *name) {
  const char *x = strrchr(name, '.');
  if (x && !strcasecmp(x, ".png")) return "image/png";
  if (x && (!strcasecmp(x, ".jpg") || !strcasecmp(x, ".jpeg"))) return "image/jpeg";
  return "application/octet-stream";
}
static void web_get(int c, const char *rel, int view) {
  char p[600]; struct stat st;
  if (!web_path_ex(rel, p, sizeof p, 1)) { web_err(c, 400, "bad path"); return; }
  int fd = open(p, O_RDONLY);
  if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode)) { if (fd >= 0) close(fd); web_err(c, 404, "not found"); return; }
  const char *name = strrchr(p, '/') + 1;
  if (web_file_head(c, web_type(name), (long long)st.st_size, name, view)) { close(fd); return; }
  static char buf[1 << 18];
  for (long long left = st.st_size; left > 0;) {
    ssize_t r = read(fd, buf, left < (long long)sizeof buf ? (size_t)left : sizeof buf);
    if (r <= 0 || web_write(c, buf, (size_t)r)) break;
    left -= r;
  }
  close(fd);
}

/* ---- zip (stored, no compression): saves are tiny and pictures are already packed. All
 * sizes are known first, so Content-Length is exact and any unzip tool reads it. */
typedef struct { char rel[300]; uint32_t size, crc, off; uint16_t tm, dt; } ZipEnt;
static uint32_t crc_tab[256];
static uint32_t crc32_upd(uint32_t c, const unsigned char *b, size_t n) {
  if (!crc_tab[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t k = i;
      for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1;
      crc_tab[i] = k;
    }
  c = ~c;
  while (n--) c = crc_tab[(c ^ *b++) & 255] ^ (c >> 8);
  return ~c;
}
static int utf8_ok(const char *s) {                 /* zip flag 0x0800 only for real UTF-8 */
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    int k = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
    if (k < 0) return 0;
    while (k--) if ((*++p & 0xC0) != 0x80) return 0;
  }
  return 1;
}
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
static int zip_collect(const char *dir, const char *rel, ZipEnt **es, int *n, int *cap, int depth) {
  DIR *d = opendir(dir);
  struct dirent *e;
  if (!d) return 0;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;                          /* also .backup */
    char p[900], r[400]; struct stat st;
    snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
    if (snprintf(r, sizeof r, "%s/%s", rel, e->d_name) >= (int)sizeof(((ZipEnt *)0)->rel)) continue;
    if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (depth < 2) zip_collect(p, r, es, n, cap, depth + 1); continue; }
    if (!S_ISREG(st.st_mode) || st.st_size >= 0xFFFFFFFFLL) continue;
    if (*n >= 20000) break;
    if (*n == *cap) {
      ZipEnt *ne = realloc(*es, (size_t)(*cap ? *cap * 2 : 256) * sizeof **es);
      if (!ne) break;
      *es = ne; *cap = *cap ? *cap * 2 : 256;
    }
    ZipEnt *z = &(*es)[(*n)++];
    snprintf(z->rel, sizeof z->rel, "%s", r);
    z->size = (uint32_t)st.st_size; z->crc = 0;
    struct tm tm; localtime_r(&st.st_mtime, &tm);
    if (tm.tm_year < 80) { tm.tm_year = 80; tm.tm_mon = 0; tm.tm_mday = 1; }
    z->tm = (uint16_t)(tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2);
    z->dt = (uint16_t)((tm.tm_year - 80) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday);
  }
  closedir(d);
  return 0;
}
/* exactly z->size bytes of the file (zeros if it got shorter); CRC only when out < 0 */
static int zip_pass(const ZipEnt *z, const char *base, int out, uint32_t *crc) {
  static unsigned char buf[1 << 17];
  char p[900]; snprintf(p, sizeof p, "%s/%s", base, z->rel);
  int fd = open(p, O_RDONLY);
  uint32_t c = 0;
  for (uint32_t left = z->size; left > 0;) {
    size_t want = left < sizeof buf ? left : sizeof buf;
    ssize_t r = fd >= 0 ? read(fd, buf, want) : 0;
    if (r <= 0) { memset(buf, 0, want); r = (ssize_t)want; }
    if (out < 0) c = crc32_upd(c, buf, (size_t)r);
    else if (web_write(out, buf, (size_t)r)) { if (fd >= 0) close(fd); return -1; }
    left -= (uint32_t)r;
  }
  if (fd >= 0) close(fd);
  if (crc) *crc = c;
  return 0;
}
static void web_zip(int c, const char *what) {
  static const char *const kinds[] = {"saves", "states", "screenshots"};
  int all = !strcmp(what, "all"), any = 0;
  ZipEnt *es = NULL; int n = 0, cap = 0;
  char base[600]; snprintf(base, sizeof base, "%s/mochi", WEB_CARD);
  for (int i = 0; i < 3; i++) {
    if (!all && strcmp(what, kinds[i])) continue;
    char dir[700]; snprintf(dir, sizeof dir, "%s/%s", base, kinds[i]);
    zip_collect(dir, kinds[i], &es, &n, &cap, 0);
    any = 1;
  }
  if (!any) { free(es); web_err(c, 400, "what?"); return; }
  if (n > 65535) n = 65535;
  unsigned long long total = 22;
  for (int i = 0; i < n; i++) total += 30 + 46 + 2 * strlen(es[i].rel) + (unsigned long long)es[i].size;
  if (total >= 0xFFFFFFFFULL) { free(es); web_err(c, 413, "Too much for one zip - download the parts"); return; }
  char name[64]; snprintf(name, sizeof name, "mochi-%s.zip", what);
  if (web_file_head(c, "application/zip", (long long)total, name, 0)) { free(es); return; }
  unsigned char h[46];
  uint32_t off = 0;
  for (int i = 0; i < n; i++) {
    ZipEnt *z = &es[i];
    size_t nl = strlen(z->rel);
    zip_pass(z, base, -1, &z->crc);
    z->off = off;
    memset(h, 0, 30);
    put32(h, 0x04034b50); put16(h + 4, 20); put16(h + 6, utf8_ok(z->rel) ? 0x0800 : 0); put16(h + 8, 0);
    put16(h + 10, z->tm); put16(h + 12, z->dt); put32(h + 14, z->crc);
    put32(h + 18, z->size); put32(h + 22, z->size); put16(h + 26, (unsigned)nl); put16(h + 28, 0);
    if (web_write(c, h, 30) || web_write(c, z->rel, nl) || zip_pass(z, base, c, NULL)) { free(es); return; }
    off += 30 + (uint32_t)nl + z->size;
  }
  uint32_t cd = off, cdlen = 0;
  for (int i = 0; i < n; i++) {
    ZipEnt *z = &es[i];
    size_t nl = strlen(z->rel);
    memset(h, 0, 46);
    put32(h, 0x02014b50); put16(h + 4, 20); put16(h + 6, 20); put16(h + 8, utf8_ok(z->rel) ? 0x0800 : 0); put16(h + 10, 0);
    put16(h + 12, z->tm); put16(h + 14, z->dt); put32(h + 16, z->crc); put32(h + 20, z->size);
    put32(h + 24, z->size); put16(h + 28, (unsigned)nl); put32(h + 42, z->off);
    if (web_write(c, h, 46) || web_write(c, z->rel, nl)) { free(es); return; }
    cdlen += 46 + (uint32_t)nl;
  }
  memset(h, 0, 22);
  put32(h, 0x06054b50); put16(h + 8, (unsigned)n); put16(h + 10, (unsigned)n);
  put32(h + 12, cdlen); put32(h + 16, cd);
  web_write(c, h, 22);
  free(es);
}

static void web_handle(int c) {
  static char req[16384];
  size_t n = 0; char *end = NULL;
  while (n < sizeof req - 1) {
    ssize_t r = read(c, req + n, sizeof req - 1 - n);
    if (r <= 0) return;
    n += r; req[n] = 0;
    if ((end = strstr(req, "\r\n\r\n"))) break;
  }
  if (!end) { web_err(c, 400, "header"); return; }
  *end = 0;
  const char *body = end + 4; size_t nbody = n - (size_t)(body - req);
  char method[8] = "", target[2048] = "";
  if (sscanf(req, "%7s %2047s", method, target) != 2) { web_err(c, 400, "request"); return; }
  long long clen = -1; char pin[16] = ""; int expect100 = 0;
  for (char *l = strstr(req, "\r\n"); l; l = strstr(l + 2, "\r\n")) {
    if (!strncasecmp(l + 2, "Content-Length:", 15)) clen = atoll(l + 17);
    else if (!strncasecmp(l + 2, "X-Pin:", 6)) sscanf(l + 8, " %15s", pin);
    else if (!strncasecmp(l + 2, "Expect:", 7) && strstr(l + 9, "100")) expect100 = 1;  /* 100-continue */
  }
  char *q = strchr(target, '?');
  if (q) *q++ = 0;
  if (!*pin && q) web_arg(q, "pin", pin, sizeof pin);       /* plain download links */
  if (!strcmp(method, "GET") && (!strcmp(target, "/") || !strcmp(target, "/index.html"))) {
    FILE *f = fopen(WEBROOT "/index.html", "rb");
    if (!f) { web_send(c, 404, "text/plain", "missing page", -1); return; }
    static char page[1 << 17];
    size_t len = fread(page, 1, sizeof page, f); fclose(f);
    web_send(c, 200, "text/html; charset=utf-8", page, (long)len);
    return;
  }
  if (strncmp(target, "/api/", 5)) { web_send(c, 404, "text/plain", "not found", -1); return; }
  /* wrong code: 1 s each, and after 5 wrong codes in a row 30 s for every further try,
   * so guessing all 10000 codes takes days, not hours */
  static int wrong;
  if (strcmp(pin, wd_pin)) {
    wrong++;
    sleep(wrong > 5 ? 30 : 1);
    web_err(c, 403, wrong > 5 ? "Too many wrong codes - wait a little" : "wrong code");
    return;
  }
  wrong = 0;
  if (expect100 && write(c, "HTTP/1.1 100 Continue\r\n\r\n", 25) < 0) return;
  char path[1024] = "";
  if (q) web_arg(q, "path", path, sizeof path);
  const char *api = target + 5;
  if (!strcmp(api, "hello")) web_json(c, 200, "{\"ok\":true}");
  else if (!strcmp(api, "info")) web_info(c);
  else if (!strcmp(api, "list")) web_list(c, path);
  else if (!strcmp(api, "get")) {
    char v[4] = ""; if (q) web_arg(q, "view", v, sizeof v);
    web_get(c, path, v[0] == '1');
  } else if (!strcmp(api, "zip")) {
    char w[16] = ""; if (q) web_arg(q, "what", w, sizeof w);
    web_zip(c, w);
  }
  else if (!strcmp(api, "put") && !strcmp(method, "PUT")) web_put(c, path, clen, body, nbody);
  else if (!strcmp(api, "mkdir") && !strcmp(method, "POST")) {
    char p[600];
    if (!web_path(path, p, sizeof p)) { web_err(c, 400, "bad path"); return; }
    web_mkdirs(p); mkdir(p, 0755);
    web_json(c, 200, "{\"ok\":true}");
  } else if (!strcmp(api, "del") && !strcmp(method, "POST")) {
    char p[600]; struct stat st;
    if (!web_path(path, p, sizeof p) || !strchr(path, '/')) { web_err(c, 400, "bad path"); return; }
    if (stat(p, &st)) { web_err(c, 404, "not found"); return; }
    if (S_ISDIR(st.st_mode) ? rmdir(p) : unlink(p)) { web_err(c, 409, "Only empty folders can be removed"); return; }
    web_status("D %d %s\n", ++web_files, "");             /* counts as a change: Home rescans */
    web_json(c, 200, "{\"ok\":true}");
  } else web_err(c, 404, "unknown");
}

static int webd(const char *pin) {
  wd_pin = pin;
  signal(SIGPIPE, SIG_IGN);
  int port = getenv("XUMM_WEB_PORT") ? atoi(getenv("XUMM_WEB_PORT")) : 80;
  int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) {
    fprintf(stderr, "webd: port %d: %s\n", port, strerror(errno));
    web_status("E %s\n", strerror(errno));
    return 1;
  }
  web_status("D 0 \n");
  pid_t parent = getppid();
  fprintf(stderr, "webd: listening on %d\n", port);
  /* Browsers open spare connections that send nothing until later; serving strictly one
   * connection at a time would let such a socket stall every other request. So accepted
   * connections wait in a small pool and are served only once a request has arrived;
   * idle ones are dropped after 20 s. */
  enum { NPOOL = 16 };
  int pool[NPOOL]; Uint32 since[NPOOL]; int np = 0;
  while (getppid() == parent) {                        /* the launcher went away: stop too */
    struct pollfd pf[NPOOL + 1];
    pf[0].fd = s; pf[0].events = POLLIN; pf[0].revents = 0;
    for (int i = 0; i < np; i++) { pf[i + 1].fd = pool[i]; pf[i + 1].events = POLLIN; pf[i + 1].revents = 0; }
    int r = poll(pf, np + 1, 1000);
    Uint32 now = (Uint32)time(NULL);
    for (int i = np - 1; i >= 0; i--) {
      int c = pool[i], ready = r > 0 && (pf[i + 1].revents & (POLLIN | POLLHUP | POLLERR));
      if (!ready && now - since[i] < 20) continue;
      if (ready) {
        struct timeval tv = {30, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        web_handle(c);
        shutdown(c, SHUT_WR);
      }
      close(c);
      pool[i] = pool[--np]; since[i] = since[np];
    }
    if (r > 0 && (pf[0].revents & POLLIN)) {
      int c = accept(s, NULL, NULL);
      if (c >= 0) {
        if (np == NPOOL) { close(pool[0]); pool[0] = pool[--np]; since[0] = since[np]; }   /* oldest idle */
        pool[np] = c; since[np++] = (Uint32)time(NULL);
      }
    }
  }
  for (int i = 0; i < np; i++) close(pool[i]);
  close(s);
  return 0;
}
