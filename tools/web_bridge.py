"""Interfaz Web Bridge: authenticated HTTPS + a private, current Chromium session.

Run init once, provision client.json to the S3 over USB, then run serve.
No personal desktop browser profile is accessed. No external proxy is used.
"""
import argparse
import asyncio
import base64
import datetime as dt
import hmac
import io
import ipaddress
import json
import re
import secrets
import signal
import socket
import ssl
import struct
import time
import zlib
from pathlib import Path
from urllib.parse import urlsplit

from aiohttp import web
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID
from PIL import Image
from playwright.async_api import async_playwright

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / 'private/web-bridge'
WIDTH, HEIGHT = 240, 236
RESOLUTIONS = {'fit': (240, 236), 'mobile': (360, 640), 'desktop': (1280, 720)}


def web_url(value):
    if not isinstance(value, str) or len(value) > 2048 or any(ord(c) < 32 for c in value):
        raise ValueError('Invalid web address')
    parsed = urlsplit(value)
    if parsed.scheme not in ('http', 'https') or not parsed.hostname or parsed.username or parsed.password:
        raise ValueError('Only HTTP and HTTPS addresses are supported')
    return value


def initialise(folder, host, port):
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    if any((folder / f).exists() for f in ('client.json', 'server.json', 'server-key.pem', 'server.pem')):
        raise ValueError('Existing bridge files found. Choose an empty directory.')
    if not 1 <= port <= 65535:
        raise ValueError('Port must be between 1 and 65535')
    address = ipaddress.ip_address(host)
    if (address.version != 4 or not address.is_private or address.is_loopback
            or address.is_unspecified or address.is_reserved or address.is_link_local):
        raise ValueError('Use a private LAN IPv4 address reachable by the S3')
    key = ec.generate_private_key(ec.SECP256R1())
    subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'Interfaz Web Bridge')])
    now = dt.datetime.now(dt.timezone.utc)
    cert = (x509.CertificateBuilder().subject_name(subject).issuer_name(subject)
            .public_key(key.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now - dt.timedelta(days=1)).not_valid_after(now + dt.timedelta(days=3650))
            .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(address)]), critical=False)
            .sign(key, hashes.SHA256()))
    pem = cert.public_bytes(serialization.Encoding.PEM).decode()
    (folder / 'server.pem').write_text(pem)
    def write_private(name, data):
        import os
        fd = os.open(folder / name, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)

    write_private('server-key.pem', key.private_bytes(serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    token = secrets.token_hex(32)
    config = {'version': 1, 'endpoint': f'https://{host}:{port}', 'token': token, 'ca': pem}
    write_private('client.json', json.dumps(config, indent=2).encode())
    write_private('server.json', json.dumps({'host': host, 'port': port, 'token': token,
                                             'public_only': True, 'chromium_sandbox': True}, indent=2).encode())
    print('Created private bridge configuration:', folder)


class Browser:
    def __init__(self, public_only=False, sandbox=False):
        self.lock = asyncio.Lock()
        self.focus = None
        self.page = None
        self.runtime = None
        self.browser = None
        self.agent = 'mobile'
        self.resolution = 'fit'
        self.height = HEIGHT
        self.drag_id = None
        self.transform = (1.0, 0, 0, WIDTH, HEIGHT)
        self.public_only = public_only
        self.sandbox = sandbox
        self.stopped = asyncio.Event()
        self.dns_cache = {}
        self.zoom = 100
        self.zoom_script = None
        self.scroll_cache = None

    async def start(self):
        self.runtime = await async_playwright().start()
        self.browser = await self.runtime.chromium.launch(headless=True,
            chromium_sandbox=self.sandbox,
            args=['--force-webrtc-ip-handling-policy=disable_non_proxied_udp'] if self.public_only else [])
        self.browser.on('disconnected', self.stopped.set)
        self.context = await self.browser.new_context(viewport={'width': WIDTH, 'height': HEIGHT},
            device_scale_factor=1, is_mobile=True, has_touch=True, accept_downloads=False,
            service_workers='block' if self.public_only else 'allow')
        await self.context.route('**/*', self.filter_request)
        if self.public_only:
            await self.context.route_web_socket('**/*', self.filter_websocket)
        self.page = await self.context.new_page()
        self.page.on('crash', self.stopped.set)
        self.page.on('close', self.stopped.set)
        self.cdp = await self.context.new_cdp_session(self.page)
        await self.configure('mobile', 'fit', reload=False)
        self.page.set_default_timeout(12000)
        self.page.on('dialog', lambda d: d.dismiss())
        self.context.on('page', self.close_popup)
        await self.page.set_content('<meta name="viewport" content="width=device-width"><h2>Interfaz Web</h2><p>Enter a web address to begin.</p>')

    async def configure(self, agent, resolution, reload=True, height=None, zoom=None):
        if agent not in ('mobile', 'desktop') or resolution not in RESOLUTIONS:
            raise ValueError('Unsupported browser profile')
        if height is not None and height not in (236, 320):
            raise ValueError('Unsupported screen size')
        if zoom is not None and zoom not in (20, 50, 70, 100, 120, 150, 180, 200):
            raise ValueError('Unsupported zoom')
        changed = (agent, resolution) != (self.agent, self.resolution)
        self.agent, self.resolution = agent, resolution
        if height is not None:self.height=height
        width, height = self.viewport()
        version = self.browser.version
        mobile = agent == 'mobile'
        platform = 'Linux; Android 13; Interfaz' if mobile else 'Windows NT 10.0; Win64; x64'
        ua = f'Mozilla/5.0 ({platform}) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/{version}'
        ua += ' Mobile Safari/537.36' if mobile else ' Safari/537.36'
        await self.page.set_viewport_size({'width': width, 'height': height})
        await self.cdp.send('Network.setUserAgentOverride', {'userAgent': ua,
            'platform': 'Linux armv8l' if mobile else 'Win32', 'userAgentMetadata': {
                'brands': [{'brand': 'Chromium', 'version': version.split('.')[0]}],
                'fullVersionList': [{'brand': 'Chromium', 'version': version}],
                'platform': 'Android' if mobile else 'Windows', 'platformVersion': '13.0.0' if mobile else '10.0.0',
                'architecture': 'arm' if mobile else 'x86', 'model': 'Interfaz' if mobile else '',
                'mobile': mobile, 'bitness': '64'}})
        await self.cdp.send('Emulation.setDeviceMetricsOverride', {
            'width': width, 'height': height, 'deviceScaleFactor': 1, 'mobile': mobile})
        if zoom is not None:self.zoom=zoom
        if self.zoom_script:
            await self.cdp.send('Page.removeScriptToEvaluateOnNewDocument', {'identifier':self.zoom_script})
        script = f"document.addEventListener('DOMContentLoaded',()=>document.documentElement.style.setProperty('zoom','{self.zoom / 100}','important'),{{once:true}})"
        self.zoom_script = (await self.cdp.send('Page.addScriptToEvaluateOnNewDocument', {'source':script}))['identifier']
        await self.page.evaluate('(z)=>{if(document.documentElement)document.documentElement.style.setProperty("zoom",String(z),"important")}',self.zoom/100)
        self.focus = None
        if changed and reload and self.page.url.startswith(('http://', 'https://')):
            await self.page.reload(wait_until='domcontentloaded', timeout=25000)

    def viewport(self):
        return (WIDTH, self.height) if self.resolution == 'fit' else RESOLUTIONS[self.resolution]

    def point(self, x, y):
        scale,left,top,width,height=self.transform
        return max(0,min(width-1,(x-left)/scale)), max(0,min(height-1,(y-top)/scale))

    async def close_popup(self, page):
        if page != self.page:
            await page.close()

    async def filter_request(self, route):
        # File URLs and local process resources never become web pages.
        scheme = urlsplit(route.request.url).scheme
        if scheme not in ('http', 'https', 'data', 'blob', 'about'):
            await route.abort()
        elif self.public_only and scheme in ('http', 'https') and not await self.public_address(route.request.url):
            await route.abort()
        else:
            await route.continue_()

    async def public_address(self, url):
        """Reject private destinations, including names resolving to LAN addresses."""
        host = urlsplit(url).hostname
        if not host:
            return False
        cached = self.dns_cache.get(host)
        if cached and cached[0] > time.monotonic():
            return cached[1]
        try:
            addresses = await asyncio.wait_for(asyncio.get_running_loop().getaddrinfo(
                host, None, type=socket.SOCK_STREAM), timeout=4)
            allowed = bool(addresses) and all(ipaddress.ip_address(row[4][0]).is_global for row in addresses)
        except (OSError, ValueError, asyncio.TimeoutError):
            allowed = False
        if len(self.dns_cache) >= 512:
            self.dns_cache.clear()
        self.dns_cache[host] = (time.monotonic() + 30, allowed)
        return allowed

    async def filter_websocket(self, route):
        if await self.public_address(route.url):
            route.connect_to_server()
        else:
            await route.close()

    @staticmethod
    def navigation_changed(exc):
        return any(message in str(exc) for message in (
            'Execution context was destroyed', 'Cannot find context with specified id',
            'Unable to adopt element handle from a different document',
            'JSHandles can be evaluated only in the context they were created'))

    async def compositor_update(self):
        try:
            await self.page.evaluate('new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)))')
        except Exception as exc:
            if not self.navigation_changed(exc):
                raise

    async def action(self, data):
        async with self.lock:
            started = time.perf_counter()
            operation = data.get('op')
            if self.drag_id is not None and operation not in ('drag','frame'):
                await self.cdp.send('Input.dispatchTouchEvent', {'type':'touchCancel','touchPoints':[]})
                self.drag_id=None
            if operation != 'configure' and ('agent' in data or 'resolution' in data):
                profile = (data.get('agent', self.agent), data.get('resolution', self.resolution))
                if profile != (self.agent, self.resolution) or data.get('screen_height',self.height)!=self.height or data.get('zoom',self.zoom)!=self.zoom:
                    await self.configure(*profile, reload=operation != 'navigate',height=data.get('screen_height',self.height),zoom=data.get('zoom',self.zoom))
            if operation == 'navigate':
                self.focus = None
                address = web_url(data.get('url'))
                for attempt in range(2):
                    try:
                        await self.page.goto(address, wait_until='domcontentloaded', timeout=25000)
                        break
                    except Exception as exc:
                        # A previous failed TLS navigation can still be committing
                        # Chromium's error page. Retry that interrupted GET once.
                        if attempt or 'net::ERR_ABORTED' not in str(exc):
                            raise
                        await asyncio.sleep(.25)
            elif operation == 'back':
                self.focus = None
                await self.page.go_back(wait_until='domcontentloaded', timeout=25000)
            elif operation == 'forward':
                self.focus = None
                await self.page.go_forward(wait_until='domcontentloaded', timeout=25000)
            elif operation == 'reload':
                self.focus = None
                await self.page.reload(wait_until='domcontentloaded', timeout=25000)
            elif operation == 'tap':
                x, y = int(data.get('x', 0)), int(data.get('y', 0))
                if not (0 <= x < WIDTH and 0 <= y < self.height):
                    raise ValueError('Point outside viewport')
                scale, left, top, width, height = self.transform
                if left <= x < left + width * scale and top <= y < top + height * scale:
                    await self.page.touchscreen.tap((x - left) / scale, (y - top) / scale)
                else:
                    operation = 'frame'  # Letterbox space is not an interactive page.
            elif operation == 'drag':
                gesture=int(data.get('id',0))
                if self.drag_id!=gesture:
                    if self.drag_id is not None:
                        await self.cdp.send('Input.dispatchTouchEvent', {'type':'touchCancel','touchPoints':[]})
                    x,y=self.point(float(data['x0']),float(data['y0']))
                    await self.cdp.send('Input.dispatchTouchEvent', {'type':'touchStart','touchPoints':[{'x':x,'y':y,'id':0}]})
                    self.drag_id=gesture
                x,y=self.point(float(data['x']),float(data['y']))
                await self.cdp.send('Input.dispatchTouchEvent', {'type':'touchMove','touchPoints':[{'x':x,'y':y,'id':0}]})
                if data.get('end') is True:
                    await self.cdp.send('Input.dispatchTouchEvent', {'type':'touchEnd','touchPoints':[]})
                    self.drag_id=None
                await self.compositor_update()
            elif operation == 'scroll':
                width, height = self.viewport()
                await self.page.mouse.move(width // 2, height // 2)
                await self.page.mouse.wheel(0, max(-1200, min(1200, int(data.get('dy', 0)))) / self.transform[0])
                # Wait for a compositor update, not a fixed network-visible pause.
                await self.compositor_update()
            elif operation == 'text':
                value = data.get('text', '')
                if not isinstance(value, str) or len(value) > 4096:
                    raise ValueError('Text exceeds limit')
                if self.focus is None or not await self.focus.evaluate('(e)=>e.isConnected'):
                    raise ValueError('The input is no longer available')
                element = self.focus.as_element()
                if element is None:
                    raise ValueError('No input selected')
                await element.fill(value)
                await element.press('Tab')
                self.focus = None
            elif operation == 'configure':
                await self.configure(data.get('agent', self.agent), data.get('resolution', self.resolution),height=data.get('screen_height',self.height),zoom=data.get('zoom',self.zoom))
            elif operation != 'frame':
                raise ValueError('Unknown action')
            deadline = time.monotonic() + 4
            while True:
                root = None
                try:
                    root = await self.page.evaluate_handle('document.documentElement')
                    return await self.capture(data, operation, started, root)
                except Exception as exc:
                    if not self.navigation_changed(exc) or time.monotonic() >= deadline:
                        raise
                    self.focus = None
                    await asyncio.sleep(.03)
                finally:
                    if root is not None:
                        await root.dispose()

    async def capture(self, data, operation, started, document):
        # A navigation replaces the root element. Reapply page zoom before
        # reading layout, including pages that replace their initial document.
        zoom_changed=await self.page.evaluate('''z=>{let e=document.documentElement;
            if(e.style.getPropertyValue('zoom')===String(z))return false;
            e.style.setProperty('zoom',String(z),'important');return true;}''',self.zoom/100)
        if zoom_changed:
            self.scroll_cache=None
            await self.compositor_update()
        if operation == 'tap' or (operation == 'drag' and data.get('end') is True):
            self.focus = await self.page.evaluate_handle('document.activeElement')
        details = await self.page.evaluate('''() => ({title:document.title,
            x:scrollX, y:scrollY, max:Math.max(0,document.scrollingElement.scrollHeight-innerHeight),
            maxX:Math.max(0,document.scrollingElement.scrollWidth-innerWidth),
            innerWidth, innerHeight, background: [document.body,document.documentElement].filter(Boolean)
                  .map(e=>getComputedStyle(e).backgroundColor).find(c=>!['rgba(0, 0, 0, 0)','transparent'].includes(c))||'rgb(255, 255, 255)'})''')
        meta = {'url': self.page.url, 'title': details['title'][:160],
                'width': WIDTH, 'height': self.height, 'input': False,
                'compact_actions': True,
                'agent': self.agent, 'resolution': self.resolution, 'zoom': self.zoom,
                'viewport': self.viewport()}
        if (operation == 'tap' or (operation == 'drag' and data.get('end') is True)) and self.focus:
            field = await self.focus.evaluate('''e => ({editable: !e.disabled && !e.readOnly &&
              (e.tagName==='TEXTAREA'||(e.tagName==='INPUT' && ['text','search','url','email','tel','password','number'].includes(e.type))),
              value:e.value||'', password:e.type==='password'})''')
            if field['editable']:
                meta.update(input=True, value=field['value'][:4096], password=field['password'])
        captured = time.perf_counter()
        base_width, base_height = self.viewport()
        scale = min(WIDTH/base_width, self.height/base_height)
        fitted_size = (round(base_width*scale),round(base_height*scale))
        left,top = (WIDTH-fitted_size[0])//2,(self.height-fitted_size[1])//2
        buffered = data.get('scroll_buffer') is True and abs(details['innerWidth']-base_width)<2
        cached=self.scroll_cache
        moving=operation=='drag' and data.get('end') is not True or operation=='frame' and self.drag_id is not None
        if (buffered and moving and cached and not zoom_changed
                and data.get('frame_hash')==cached['meta']['frame_hash']
                and self.page.url==cached['url'] and time.monotonic()-cached['time']<.4
                and (details['x']!=cached['scroll_x'] or details['y']!=cached['scroll_y'])):
            bx=round((details['x']-cached['x'])*scale);by=round((details['y']-cached['y'])*scale)
            if bx>=0 and by>=0 and bx+fitted_size[0]<=cached['meta']['buffer']['width'] and by+fitted_size[1]<=cached['meta']['buffer']['height']:
                meta.update(buffer=dict(cached['meta']['buffer'],x=bx,y=by),
                    scroll=dict(cached['meta']['scroll'],x=round(details['x']*scale),y=round(details['y']*scale)),
                    frame_hash=cached['meta']['frame_hash'],background=cached['meta']['background'],
                    unchanged=True,capture_ms=0,server_ms=round((time.perf_counter()-started)*1000))
                if not await document.evaluate('(root)=>root===document.documentElement'):
                    raise RuntimeError('Execution context was destroyed during capture')
                header=json.dumps(meta,ensure_ascii=False).encode()
                return struct.pack('<I',len(header))+header
        options = {'format':'jpeg','quality':72,'fromSurface':True,'captureBeyondViewport':buffered,'optimizeForSpeed':True}
        if buffered:
            # Keep the page's viewport/layout unchanged; capture neighboring
            # document pixels, then retain the viewport-to-touch transform.
            x=max(0,round(details['x']-80/scale));y=max(0,round(details['y']-160/scale))
            right=min(details['maxX']+base_width,round(details['x']+base_width+80/scale))
            bottom=min(details['max']+base_height,round(details['y']+base_height+160/scale))
            options['clip']={'x':x,'y':y,'width':right-x,'height':bottom-y,'scale':1}
        encoded = await self.cdp.send('Page.captureScreenshot', options)
        shot = base64.b64decode(encoded['data'])
        picture = Image.open(io.BytesIO(shot))
        width, height = picture.size
        self.transform = (scale, left, top, base_width, base_height)
        if buffered:
            resized=(max(1,round(width*scale)),max(1,round(height*scale)))
            meta['buffer']={'width':resized[0],'height':resized[1],
                'x':round((details['x']-x)*scale),'y':round((details['y']-y)*scale)}
            if picture.size!=resized:
                picture=picture.convert('RGB').resize(resized,Image.Resampling.BILINEAR)
                stream=io.BytesIO();picture.save(stream,format='JPEG',quality=76);shot=stream.getvalue()
        elif (width, height) != (WIDTH, self.height):
            fitted = picture.convert('RGB').resize(fitted_size, Image.Resampling.BILINEAR)
            canvas = Image.new('RGB', (WIDTH, self.height), '#20242a')
            canvas.paste(fitted, (left, top))
            stream = io.BytesIO(); canvas.save(stream, format='JPEG', quality=76)
            shot = stream.getvalue()
        meta['scroll'] = {'y':round(details['y']*scale), 'maximum':round(details['max']*scale),
            'x':round(details['x']*scale),'maximum_x':round(details['maxX']*scale),
            'predict':abs(details['innerWidth']-base_width)<2, 'top':top, 'height':fitted_size[1],
            'left':left,'width':fitted_size[0]}
        # A navigation can also commit between metadata and the screenshot.
        if not await document.evaluate('(root)=>root===document.documentElement'):
            raise RuntimeError('Execution context was destroyed during capture')
        colors = [int(v) for v in re.findall(r'\d+', details['background'])[:3]]
        if len(colors) == 3:
            red, green, blue = colors
            meta['background'] = ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)
        meta['capture_ms'] = round((time.perf_counter()-captured)*1000)
        meta['server_ms'] = round((time.perf_counter()-started)*1000)
        meta['frame_hash'] = zlib.crc32(shot) & 0xffffffff
        if buffered:
            self.scroll_cache={'url':self.page.url,'time':time.monotonic(),'x':x,'y':y,
                'scroll_x':details['x'],'scroll_y':details['y'],'meta':dict(meta)}
        meta['unchanged'] = operation == 'frame' and data.get('frame_hash') == meta['frame_hash']
        if meta['unchanged']:
            shot = b''
        header = json.dumps(meta, ensure_ascii=False).encode()
        return struct.pack('<I', len(header)) + header + shot

    async def stop(self):
        if self.browser:
            await self.browser.close()
        if self.runtime:
            await self.runtime.stop()


async def serve(folder):
    config = json.loads((folder / 'server.json').read_text())
    proxy = config.get('behind_proxy', False)
    if proxy and not ipaddress.ip_address(config['host']).is_loopback:
        raise ValueError('Plain HTTP behind a proxy must bind to a loopback address')
    if len(config.get('token', '')) < 32:
        raise ValueError('A private authentication token is required')
    engine = Browser(public_only=config.get('public_only', False), sandbox=config.get('chromium_sandbox', False))
    await engine.start()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGTERM, signal.SIGINT):
        try:
            loop.add_signal_handler(sig, engine.stopped.set)
        except NotImplementedError:  # Windows uses asyncio.run's interrupt handler.
            pass

    async def action(request):
        supplied = request.headers.get('Authorization', '')
        if not hmac.compare_digest(supplied, 'Bearer ' + config['token']):
            return web.json_response({'error': 'Unauthorised'}, status=401)
        if request.headers.get('Origin'):
            return web.json_response({'error': 'Browser origins are not permitted'}, status=403)
        try:
            compact = request.headers.get('X-Interfaz-Action')
            if compact is not None:
                if len(compact) > 1024:
                    raise ValueError('Action header too large')
                data = json.loads(compact)
                if not isinstance(data, dict) or data.get('op') not in ('frame', 'tap', 'scroll','drag'):
                    raise ValueError('This action requires a request body')
            else:
                data = await request.json()
            if not isinstance(data, dict):
                raise ValueError('Expected an object')
            async with asyncio.timeout(32):
                frame = await engine.action(data)
            return web.Response(body=frame, content_type='application/octet-stream', headers={'Cache-Control': 'no-store'})
        except Exception as exc:
            if isinstance(exc, TimeoutError):
                # Recover an unresponsive renderer through the service manager.
                # Never replay a click, form submission or other user action.
                engine.stopped.set()
            # Do not echo URLs with query strings, field contents or tokens.
            code = re.search(r'net::[A-Z_0-9]+', str(exc))
            reason = code.group(0) if code else type(exc).__name__
            print('Browser action failed: ' + reason, flush=True)
            return web.json_response({'error': 'Browser action failed: ' + reason}, status=502)

    app = web.Application(client_max_size=16384)
    app.router.add_post('/v1/action', action)
    context = None
    if not proxy:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(folder / 'server.pem', folder / 'server-key.pem')
    runner = web.AppRunner(app, access_log=None)
    await runner.setup()
    site = web.TCPSite(runner, config['host'], config['port'], ssl_context=context)
    await site.start()
    scheme = 'http' if proxy else 'https'
    print(f"Interfaz Web Bridge ready on {scheme}://{config['host']}:{config['port']}", flush=True)
    try:
        await engine.stopped.wait()
    finally:
        try:
            async with asyncio.timeout(8):
                await runner.cleanup()
                await engine.stop()
        except TimeoutError:
            pass


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('action', choices=['init', 'serve'])
    p.add_argument('--directory', type=Path, default=DEFAULT)
    p.add_argument('--host')
    p.add_argument('--port', type=int, default=8443)
    a = p.parse_args()
    if a.action == 'init':
        if not a.host:
            p.error('init requires --host with the LAN IPv4 address of this computer')
        initialise(a.directory, a.host, a.port)
    else:
        asyncio.run(serve(a.directory))


if __name__ == '__main__':
    main()
