#include "mixvera/ui/web_controller.hpp"

#include <QHostAddress>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

#include <utility>

namespace mixvera::ui {

namespace {

void respond(QTcpSocket* socket, int status, const QByteArray& contentType, const QByteArray& body)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const char* reason = "OK";
    if (status == 400) {
        reason = "Bad Request";
    } else if (status == 401) {
        reason = "Unauthorized";
    } else if (status == 404) {
        reason = "Not Found";
    }
    QByteArray header = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\n";
    header += "Content-Type: " + contentType + "\r\n";
    header += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    header += "Cache-Control: no-store\r\n";
    header += "Connection: close\r\n\r\n";
    socket->write(header);
    socket->write(body);
    socket->disconnectFromHost();
}

void respondJson(QTcpSocket* socket, const QJsonObject& object, int status = 200)
{
    respond(socket, status, QByteArrayLiteral("application/json"),
        QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

WebController::WebController(QObject* parent)
    : QObject(parent)
{
}

WebController::~WebController()
{
    stop();
}

void WebController::setCallbacks(StatusProvider status, CommandHandler command)
{
    status_ = std::move(status);
    command_ = std::move(command);
}

bool WebController::start(bool allowLan, int port, const QString& token, QString* error)
{
    stop();
    token_ = token;
    tcp_ = std::make_unique<QTcpServer>();
    const QHostAddress address = allowLan ? QHostAddress(QHostAddress::AnyIPv4)
                                          : QHostAddress(QHostAddress::LocalHost);
    if (!tcp_->listen(address, static_cast<quint16>(port))) {
        if (error) {
            *error = tcp_->errorString();
        }
        stop();
        return false;
    }
    connect(tcp_.get(), &QTcpServer::newConnection, this, &WebController::acceptConnection);
    return true;
}

void WebController::stop()
{
    if (tcp_) {
        tcp_->close();
        tcp_.reset();
    }
}

int WebController::port() const
{
    return tcp_ && tcp_->isListening() ? tcp_->serverPort() : 0;
}

void WebController::acceptConnection()
{
    while (QTcpSocket* socket = tcp_->nextPendingConnection()) {
        auto buffer = std::make_shared<QByteArray>();
        auto handled = std::make_shared<bool>(false);
        connect(socket, &QTcpSocket::readyRead, this,
            [this, socket, buffer, handled] { readRequest(socket, buffer, handled); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        if (socket->bytesAvailable() > 0) {
            readRequest(socket, buffer, handled);
        }
    }
}

void WebController::readRequest(QTcpSocket* socket, const std::shared_ptr<QByteArray>& buffer,
    const std::shared_ptr<bool>& handled)
{
    if (*handled) {
        socket->readAll();
        return;
    }
    buffer->append(socket->readAll());
    const int headerEnd = buffer->indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        if (buffer->size() > 64 * 1024) {
            *handled = true;
            respond(socket, 400, QByteArrayLiteral("text/plain"),
                QByteArrayLiteral("request headers too large"));
        }
        return;
    }

    const QList<QByteArray> lines = buffer->left(headerEnd).split('\n');
    const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');
    if (requestLine.size() < 2) {
        *handled = true;
        respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("bad request"));
        return;
    }
    const QByteArray method = requestLine.at(0).trimmed().toUpper();
    QByteArray target = requestLine.at(1).trimmed();
    QByteArray authorization;
    int contentLength = 0;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray name = line.left(colon).trimmed().toLower();
        const QByteArray value = line.mid(colon + 1).trimmed();
        if (name == "authorization") {
            authorization = value;
        } else if (name == "content-length") {
            contentLength = value.toInt();
        }
    }
    if (contentLength > 0) {
        if (contentLength > 1024 * 1024) {
            *handled = true;
            respond(socket, 400, QByteArrayLiteral("text/plain"),
                QByteArrayLiteral("request body too large"));
            return;
        }
        if (buffer->size() < headerEnd + 4 + contentLength) {
            return;
        }
        const QByteArray body = buffer->mid(headerEnd + 4, contentLength);
        if (!body.isEmpty()) {
            target += target.contains('?') ? '&' : '?';
            target += body;
        }
    }

    *handled = true;
    handle(socket, method, target, authorization);
}

void WebController::handle(QTcpSocket* socket, const QByteArray& method, const QByteArray& target,
    const QByteArray& authorization)
{
    if (method != "GET" && method != "POST") {
        respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("unsupported method"));
        return;
    }

    const QUrl url(QString::fromUtf8(target));
    if (!url.isValid()) {
        respond(socket, 400, QByteArrayLiteral("text/plain"), QByteArrayLiteral("invalid url"));
        return;
    }
    const QUrlQuery query(url);
    const QString path = url.path();
    const bool authorized = token_.isEmpty()
        || query.queryItemValue("token") == token_
        || authorization == QByteArrayLiteral("Bearer ") + token_.toUtf8();
    if (!authorized) {
        respondJson(socket, {{"ok", false}, {"error", QStringLiteral("unauthorized")}}, 401);
        return;
    }

    if (path.isEmpty() || path == "/" || path == "/index.html") {
        respond(socket, 200, QByteArrayLiteral("text/html; charset=utf-8"), page());
        return;
    }
    if (path == "/api/status") {
        respondJson(socket, status_ ? status_() : QJsonObject{{"ok", true}});
        return;
    }
    if (path.startsWith("/api/")) {
        QString action = path.mid(5);
        QString pathValue;
        const int slash = action.indexOf('/');
        if (slash >= 0) {
            pathValue = action.mid(slash + 1);
            action = action.left(slash);
        }
        QString input = query.queryItemValue("input");
        QString text = query.queryItemValue("text");
        if (text.isEmpty()) {
            text = query.queryItemValue("on");
        }
        const int number = query.queryItemValue("layer").toInt();
        if (action == QLatin1String("input")) {
            if (input.isEmpty()) {
                input = pathValue;
            }
            action = QStringLiteral("cut");
        } else if (action == QLatin1String("preview")) {
            if (input.isEmpty()) {
                input = pathValue;
            }
        } else if (action == QLatin1String("transition")) {
            if (text.isEmpty()) {
                text = pathValue;
            }
        }
        const bool ok = command_ && command_(action, input, text, number);
        respondJson(socket,
            ok ? QJsonObject{{"ok", true}}
               : QJsonObject{{"ok", false}, {"error", QStringLiteral("unsupported or failed")}},
            ok ? 200 : 400);
        return;
    }
    respond(socket, 404, QByteArrayLiteral("text/plain"), QByteArrayLiteral("not found"));
}

QByteArray WebController::page() const
{
    return R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mixvera Remote</title>
<style>
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0;font:15px system-ui,sans-serif;background:#121418;color:#e9edf3}
header{display:flex;align-items:center;gap:14px;padding:14px 18px;background:#1b1f26;
border-bottom:1px solid #2c333d}
h1{font-size:17px;margin:0;letter-spacing:.08em;color:#ffb648}
.pill{padding:4px 10px;border-radius:999px;background:#252b34;font-size:12px}
.pill.live{background:#a52a2a;color:#fff}
main{padding:14px;display:grid;gap:14px}
.card{background:#1b1f26;border:1px solid #2c333d;border-radius:10px;padding:12px}
.bus{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.bus div{padding:10px;border-radius:8px;background:#121418}
.bus b{display:block;font-size:11px;letter-spacing:.12em;color:#9aa4b2;margin-bottom:4px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(142px,1fr));gap:8px}
button{font:inherit;color:inherit;background:#252b34;border:1px solid #343d49;border-radius:8px;
padding:10px;cursor:pointer;text-align:left}
button:active{background:#ffb648;color:#181818}
button.cut{background:#7c2222;border-color:#a52a2a}
button.auto{background:#205c3b;border-color:#2c7a50}
.row{display:flex;gap:8px;flex-wrap:wrap}
.row button{flex:1;min-width:120px;text-align:center}
input{width:100%;padding:10px;border-radius:8px;border:1px solid #343d49;background:#121418;
color:inherit}
</style></head><body>
<header><h1>MIXVERA</h1><span id="rec" class="pill">REC</span>
<span id="stream" class="pill">STREAM</span><span id="clock" class="pill"></span></header>
<main>
<div class="card bus"><div><b>PROGRAM</b><span id="program">—</span></div>
<div><b>PREVIEW</b><span id="preview">—</span></div></div>
<div class="card"><div class="row">
<button class="cut" onclick="cmd('cut')">CUT</button>
<button class="auto" onclick="cmd('auto')">AUTO</button>
<button onclick="cmd('snapshot')">SNAPSHOT</button>
<button onclick="cmd('record',{on:state.recording?'0':'1'})">REC</button>
<button onclick="cmd('stream',{on:state.streaming?'0':'1'})">STREAM</button>
</div></div>
<div class="card"><div class="grid" id="inputs"></div></div>
<div class="card"><div class="row">
<input id="alert" placeholder="Alert text">
<button onclick="cmd('alert',{text:document.getElementById('alert').value})">SEND ALERT</button>
</div></div>
</main>
<script>
const token=new URLSearchParams(location.search).get('token')||'';
let state={};
async function api(path,params){const u=new URL(path,location);
if(token)u.searchParams.set('token',token);for(const k in params||{})u.searchParams.set(k,params[k]);
const r=await fetch(u,{method:'POST'});return r.ok}
async function cmd(a,p){await api('/api/'+a,p);setTimeout(refresh,120)}
async function refresh(){const u=new URL('/api/status',location);if(token)u.searchParams.set('token',token);
const r=await fetch(u);if(!r.ok)return;state=await r.json();
document.getElementById('program').textContent=state.program||'—';
document.getElementById('preview').textContent=state.preview||'—';
document.getElementById('rec').className='pill'+(state.recording?' live':'');
document.getElementById('stream').className='pill'+(state.streaming?' live':'');
document.getElementById('clock').textContent=state.clock||'';
const g=document.getElementById('inputs');g.innerHTML='';
for(const name of state.inputs||[]){const b=document.createElement('button');
b.textContent=name;b.onclick=()=>cmd('cut',{input:name});
b.oncontextmenu=e=>{e.preventDefault();cmd('preview',{input:name})};g.appendChild(b)}
}
refresh();setInterval(refresh,1500);
</script></body></html>)HTML";
}

} // namespace mixvera::ui
