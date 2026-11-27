"""Static project integrity checks. Does not replace actual board build/field test."""
from pathlib import Path
from bs4 import BeautifulSoup
import json, re
ROOT=Path(__file__).resolve().parent.parent

def test():
    web=ROOT/'firebase_web/public'; html=(web/'index.html').read_text(encoding='utf-8')
    js=(web/'app.js').read_text(encoding='utf-8');model=(web/'model.mjs').read_text(encoding='utf-8')
    soup=BeautifulSoup(html,'html.parser')
    ids={el.get('id') for el in soup.find_all(id=True)}
    refs=set(re.findall(r"\$\('([a-zA-Z0-9_-]+)'\)",js))
    missing=refs-ids
    assert not missing, f"JS refs missing in HTML: {missing}"
    for v in (6,20,50,100):assert f'value="{v}"' in html
    assert 'serverTimestamp()' in js and 'fb.push(' in js and 'fb.set(' in js
    assert "fb.sendPasswordResetEmail" in js and 'Date.now()+60000' in js
    assert 'demoInstalled' in js and 'demoParam!==null' in js
    assert 'fault=flags & 1' in model
    assert 'getCommandResult' in model and "mode_requested" in model
    for n in range(6):
        s=(ROOT/f'stm32_cubeide/NODE_CONFIGS/Node_{n}/app.h').read_text()
        assert re.search(rf'#define APP_NODE_ID\s+{n}U',s),f'Node config {n}'
    rf=(ROOT/'stm32_cubeide/Core_Src/mesh_core.c').read_text()
    assert '#define VER   0x04U' in rf
    assert '#define MESH_NODES           6U' in (ROOT/'stm32_cubeide/Core_Inc/mesh_core.h').read_text()
    esp=(ROOT/'esp32_platformio/src/main.cpp').read_text()
    assert 'LOCAL_ADMIN_USER' in esp and 'server.authenticate(' in esp
    assert 'maxNodes\\\":6' in esp
    assert 'WiFi.mode(WIFI_AP_STA)' in esp and 'GPIO18' in esp and 'GPIO17' in esp
    assert not (ROOT/'esp32_platformio/include/secrets.h').exists()
    assert not (web/'firebase-config.js').exists()
    for f in ROOT.rglob('*.json'):json.loads(f.read_text(encoding='utf-8'))
    rules=json.loads((ROOT/'firebase_web/database.rules.json').read_text())
    v1=rules['rules']['streetlight']['v1']
    assert 'eg0jHHE7UwdxV3MiyzLuWBJ6BVv2' in v1['commands']['$commandId']['.write']
    assert 'NRSXWLDS0oSa0wn3SThuN25W1YY2' in v1['telemetry']['.write']
    assert 'node\').val() <= 5' in v1['commands']['$commandId']['.validate']
    assert "val() === 'AUTO'" in v1['commands']['$commandId']['.validate']
    assert 'schedule-ready' in ids and 'data-mode="AUTO"' in html
    print('PASS: HTML IDs, JS bindings, 4 scales, Web auth/security, AUTO core/capability, protocol version, 6 configs, project JSON, no secrets')

if __name__=='__main__':test()
