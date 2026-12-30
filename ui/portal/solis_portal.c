#include "solis_portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The page. Network names come from anyone nearby, so the script only ever
 * puts them in the page with textContent, never as HTML. */
static const char page[] =
    "<!doctype html><html lang=en><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Solis Wi-Fi setup</title><style>"
    ":root{color-scheme:dark;--bg:#1a1a1a;--card:#2c2c2e;--line:#3a3a3c;--text:#fff;--sub:#8e8e93;"
    "--accent:#0a84ff;--bad:#ff453a;--good:#30d158}"
    "*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);"
    "font:17px/1.4 -apple-system,system-ui,sans-serif}"
    "main{max-width:440px;margin:0 auto;padding:28px 16px 48px}"
    "h1{font-size:30px;margin:0}h2{font-size:15px;font-weight:600;color:var(--sub);margin:0;"
    "text-transform:uppercase;letter-spacing:.04em}.sub{color:var(--sub);margin:4px 0 24px}"
    ".head{display:flex;justify-content:space-between;align-items:center;margin:0 4px 8px}"
    "ul{list-style:none;margin:0 0 12px;padding:0;background:var(--card);border-radius:14px;overflow:hidden}"
    "li+li{border-top:1px solid var(--line)}li.muted{padding:16px;color:var(--sub)}"
    "button{font:inherit;color:inherit;border:0;cursor:pointer}"
    ".net{display:flex;width:100%;justify-content:space-between;gap:12px;padding:16px;background:none;text-align:left}"
    ".net:active{background:var(--line)}.name{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
    ".meta{color:var(--sub);white-space:nowrap}.link{background:none;color:var(--accent);padding:8px 4px}"
    "label{display:block;color:var(--sub);font-size:15px;margin:16px 4px 6px}"
    "input[type=text],input[type=password]{display:block;width:100%;margin-top:6px;padding:14px;font:inherit;"
    "color:var(--text);background:var(--card);border:1px solid var(--line);border-radius:12px}"
    "input:focus{outline:2px solid var(--accent);border-color:transparent}"
    ".check{display:flex;gap:8px;align-items:center;color:var(--text)}"
    "#go{display:block;width:100%;margin-top:24px;padding:15px;border-radius:12px;background:var(--accent);"
    "font-weight:600}#go:disabled{opacity:.5}#msg{min-height:1.4em;margin:16px 4px}.bad{color:var(--bad)}"
    ".ok{color:var(--good)}"
    "</style></head><body><main>"
    "<h1>Solis</h1><p class=sub>Choose the Wi-Fi network for your watch.</p>"
    "<section id=pick><div class=head><h2>Networks</h2>"
    "<button id=again class=link>Search again</button></div>"
    "<ul id=list><li class=muted>Searching...</li></ul>"
    "<button id=other class=link>Other network...</button></section>"
    "<form id=join hidden><button type=button id=back class=link>&lsaquo; Networks</button>"
    "<label>Network<input type=text id=ssid maxlength=32 autocomplete=off autocapitalize=none "
    "spellcheck=false required></label>"
    "<label id=pwrow>Password<input type=password id=pw maxlength=63 autocomplete=off "
    "autocapitalize=none spellcheck=false></label>"
    "<label class=check><input type=checkbox id=show> Show password</label>"
    "<button id=go type=submit>Join</button><p id=msg role=status></p></form>"
    "<section id=done hidden><h1 class=ok>Connected</h1><p>Your watch joined <b id=joined></b> and saved it. "
    "The setup network closes in a few seconds; your phone will go back to its usual Wi-Fi.</p></section>"
    "</main><script>"
    "const $=id=>document.getElementById(id);let wanted='';"
    "function bars(r){return r>-60?'\\u2582\\u2584\\u2586':r>-70?'\\u2582\\u2584':'\\u2582'}"
    "function msg(t,bad){$('msg').textContent=t;$('msg').className=bad?'bad':''}"
    "function render(d){const ul=$('list');ul.textContent='';"
    "if(!d.networks.length){const li=document.createElement('li');li.className='muted';"
    "li.textContent=d.scanning?'Searching...':'No networks found';ul.append(li)}"
    "for(const n of d.networks){const li=document.createElement('li'),b=document.createElement('button'),"
    "a=document.createElement('span'),m=document.createElement('span');b.className='net';a.className='name';"
    "m.className='meta';a.textContent=n.ssid;m.textContent=(n.secure?'\\ud83d\\udd12 ':'')+bars(n.rssi);"
    "b.append(a,m);b.onclick=()=>choose(n.ssid,n.secure);li.append(b);ul.append(li)}}"
    "async function load(){try{const d=await(await fetch('/networks',{cache:'no-store'})).json();render(d);"
    "if(d.scanning)setTimeout(load,1000)}catch(e){setTimeout(load,2000)}}"
    "function choose(ssid,secure){$('pick').hidden=true;$('join').hidden=false;$('ssid').value=ssid;"
    "$('ssid').readOnly=ssid!=='';$('pwrow').hidden=!secure;$('pw').value='';msg('');$('go').disabled=false;"
    "(ssid===''?$('ssid'):secure?$('pw'):$('go')).focus()}"
    "$('other').onclick=()=>choose('',true);"
    "$('back').onclick=()=>{$('join').hidden=true;$('pick').hidden=false};"
    "$('again').onclick=async()=>{await fetch('/scan',{method:'POST'}).catch(()=>{});"
    "$('list').innerHTML='<li class=muted>Searching...</li>';setTimeout(load,500)};"
    "$('show').onchange=e=>{$('pw').type=e.target.checked?'text':'password'};"
    "$('join').onsubmit=async e=>{e.preventDefault();const ssid=$('ssid').value,"
    "pw=$('pwrow').hidden?'':$('pw').value;"
    "if(pw&&pw.length<8){msg('Wi-Fi passwords have 8 to 63 characters.',true);return}"
    "$('go').disabled=true;msg('Joining '+ssid+'...');"
    "try{const r=await fetch('/join',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},"
    "body:new URLSearchParams({ssid,password:pw})}),d=await r.json();"
    "if(!r.ok){msg(d.error,true);$('go').disabled=false;return}wanted=ssid;setTimeout(poll,1000)}"
    "catch(e){msg(\"Couldn't reach the watch. Is your phone still on its network?\",true);"
    "$('go').disabled=false}};"
    "async function poll(){try{const d=await(await fetch('/status',{cache:'no-store'})).json();"
    "if(d.ssid===wanted&&d.state==='connected'){$('join').hidden=true;$('done').hidden=false;"
    "$('joined').textContent=wanted;return}"
    "if(d.ssid===wanted&&d.state==='failed'){msg(\"Couldn't join \"+wanted+'. Check the password and try again.',"
    "true);$('go').disabled=false;return}}catch(e){}setTimeout(poll,1000)}"
    "load();"
    "</script></body></html>";

static const char redirect_body[] = "Redirecting to the Solis setup page";

/* Appends `s` as a JSON string: quotes, backslashes and control characters escaped. */
static size_t json_string(char *out, size_t size, size_t n, const char *s)
{
    n += (size_t)snprintf(out + n, n < size ? size - n : 0, "\"");
    for (; *s && n < size; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            n += (size_t)snprintf(out + n, size - n, "\\%c", c);
        } else if (c < 0x20) {
            n += (size_t)snprintf(out + n, size - n, "\\u%04x", c);
        } else {
            out[n++] = (char)c;
            if (n < size) {
                out[n] = '\0';
            }
        }
    }
    n += (size_t)snprintf(out + n, n < size ? size - n : 0, "\"");
    return n;
}

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool solis_portal_form_value(const char *body, const char *key, char *out, size_t size)
{
    size_t key_length = strlen(key);
    for (const char *p = body; p && *p;) {
        const char *end = strchr(p, '&');
        if (!end) {
            end = p + strlen(p);
        }
        if ((size_t)(end - p) > key_length && strncmp(p, key, key_length) == 0 && p[key_length] == '=') {
            size_t n = 0;
            for (const char *v = p + key_length + 1; v < end; v++) {
                char c = *v;
                if (c == '+') {
                    c = ' ';
                } else if (c == '%' && v + 2 < end && hex(v[1]) >= 0 && hex(v[2]) >= 0) {
                    c = (char)(hex(v[1]) * 16 + hex(v[2]));
                    v += 2;
                }
                if (n + 1 >= size) {
                    return false;
                }
                out[n++] = c;
            }
            out[n] = '\0';
            return true;
        }
        p = *end ? end + 1 : end;
    }
    return false;
}

void solis_portal_make_password(char *out, size_t length, unsigned (*random)(void))
{
    static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789"; /* no 0/o, 1/l/i */
    for (size_t i = 0; i < length; i++) {
        out[i] = letters[random() % (sizeof letters - 1)];
    }
    out[length] = '\0';
}

static const char *state_name(solis_wifi_state_t state)
{
    switch (state) {
    case SOLIS_WIFI_OFF:
        return "off";
    case SOLIS_WIFI_CONNECTING:
        return "connecting";
    case SOLIS_WIFI_CONNECTED:
        return "connected";
    case SOLIS_WIFI_FAILED:
        return "failed";
    default:
        return "idle";
    }
}

static void json_reply(solis_portal_reply_t *out, int status, const char *reason, const char *buf, size_t n)
{
    out->status = status;
    out->reason = reason;
    out->type = "application/json";
    out->body = buf;
    out->length = n;
}

void solis_portal_handle(const char *method, const char *path, const char *body, char *buf, size_t size,
                         solis_portal_reply_t *out)
{
    memset(out, 0, sizeof *out);
    /* The path without its query string. */
    char route[32];
    size_t r = strcspn(path, "?");
    snprintf(route, sizeof route, "%.*s", (int)(r < sizeof route ? r : sizeof route - 1), path);
    bool get = strcmp(method, "GET") == 0, post = strcmp(method, "POST") == 0;

    if (get && (strcmp(route, "/") == 0 || strcmp(route, "/index.html") == 0)) {
        out->status = 200;
        out->reason = "OK";
        out->type = "text/html; charset=utf-8";
        out->body = page;
        out->length = sizeof page - 1;
        return;
    }
    if (get && strcmp(route, "/networks") == 0) {
        solis_wifi_network_t found[16];
        int count = solis_platform_wifi_networks(found, 16);
        size_t n = (size_t)snprintf(buf, size, "{\"scanning\":%s,\"networks\":[",
                                    solis_platform_wifi_scanning() ? "true" : "false");
        for (int i = 0; i < count && n < size; i++) {
            n += (size_t)snprintf(buf + n, size - n, "%s{\"ssid\":", i ? "," : "");
            n = json_string(buf, size, n, found[i].ssid);
            if (n < size) {
                n += (size_t)snprintf(buf + n, size - n, ",\"rssi\":%d,\"secure\":%s}", found[i].rssi,
                                      found[i].secure ? "true" : "false");
            }
        }
        if (n < size) {
            n += (size_t)snprintf(buf + n, size - n, "]}");
        }
        json_reply(out, 200, "OK", buf, n < size ? n : size - 1);
        return;
    }
    if (post && strcmp(route, "/scan") == 0) {
        solis_platform_wifi_scan();
        json_reply(out, 200, "OK", buf, (size_t)snprintf(buf, size, "{\"ok\":true}"));
        return;
    }
    if (get && strcmp(route, "/status") == 0) {
        char ssid[SOLIS_WIFI_SSID_MAX + 1] = "";
        solis_wifi_state_t state = solis_platform_wifi_state(ssid, sizeof ssid);
        size_t n = (size_t)snprintf(buf, size, "{\"state\":\"%s\",\"ssid\":", state_name(state));
        n = json_string(buf, size, n, ssid);
        if (n < size) {
            n += (size_t)snprintf(buf + n, size - n, "}");
        }
        json_reply(out, 200, "OK", buf, n < size ? n : size - 1);
        return;
    }
    if (post && strcmp(route, "/join") == 0) {
        const char *error = NULL;
        if (!body || !solis_portal_form_value(body, "ssid", out->ssid, sizeof out->ssid) || !out->ssid[0]) {
            error = "Choose a network (1 to 32 characters).";
        } else if (!solis_portal_form_value(body, "password", out->password, sizeof out->password)) {
            out->password[0] = '\0'; /* none: an open network */
        }
        size_t length = strlen(out->password);
        if (!error && length > 0 && (length < 8 || length > 63)) {
            error = "Wi-Fi passwords have 8 to 63 characters.";
        }
        if (error) {
            memset(out->password, 0, sizeof out->password);
            out->ssid[0] = '\0';
            json_reply(out, 400, "Bad Request", buf, (size_t)snprintf(buf, size, "{\"error\":\"%s\"}", error));
            return;
        }
        out->submitted = true;
        json_reply(out, 200, "OK", buf, (size_t)snprintf(buf, size, "{\"ok\":true}"));
        return;
    }
    /* Anything else, including phones checking for a captive portal
     * (captive.apple.com, connectivitycheck.gstatic.com/generate_204): send
     * them to the page. */
    out->status = 303;
    out->reason = "See Other";
    out->type = "text/plain";
    out->location = "/";
    out->body = redirect_body;
    out->length = sizeof redirect_body - 1;
}
