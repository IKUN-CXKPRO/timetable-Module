#!/usr/bin/env python3
"""Execute packaged Q66/O66/N66 entries and their version rejection cases.
LuaLVGL, files, NSH and native execution are explicit seams; no device claim.
"""
from pathlib import Path
import json, struct, sys, tomllib
from lupa.lua54 import LuaRuntime
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'toolchain/packaging'))
import watchface_container as container

STUBS=rb'''
SCRIPT_PATH='/res/'
FILES={}; WRITES={}; READS={}; COMMANDS={}; LABELS={}; LOADED=false
NATIVE_CALLS=0
MEMORY={[0x20001008]=0x20002000,[0x20002000]=0x20003000,[0x20003010]=0x7ffffffe,[0x20003030]=BOOTWORD}
local function native_open(path,mode)
    if path=='/dev/timetable' and not LOADED then return nil end
    if mode=='rb' and path~='/dev/timetable' and FILES[path]==nil then return nil end
    local file={path=path,pos=1}
    if mode=='wb' then FILES[path]='' end
    function file:read(n)
        table.insert(READS,self.path)
        local data=self.path=='/dev/timetable' and string.pack('<I4I4I4I4',0x31305454,0,0xc9,15) or FILES[self.path]
        if n=='*a' then return data end
        local result=data:sub(self.pos,self.pos+n-1);self.pos=self.pos+#result;return result
    end
    function file:write(data)
        table.insert(WRITES,self.path);FILES[self.path]=(FILES[self.path] or '')..data;return self
    end
    function file:close() return true end
    return file
end
io.open=(function(original) return function(path,mode) return original(path,mode) end end)(native_open)
local function native_execute(command)
    table.insert(COMMANDS,command)
    local addr,path=command:match('^mw (%x+) 4 > (.+)$')
    if addr then FILES[path]=string.format('value=0x%08x',assert(MEMORY[tonumber(addr,16)],addr));return 0 end
    local at,value=command:match('^mw (%x+)=(%x+)$')
    if at then MEMORY[tonumber(at,16)]=tonumber(value,16);return 0 end
    if O66 and command:find('exec 0x20003021',1,true) then
        NATIVE_CALLS=NATIVE_CALLS+1
        if COOPERATIVE and MEMORY[0x20003f50]==1 then
            MEMORY[0x20003f20]=0xfffffd9f
        elseif COOPERATIVE and NATIVE_CALLS<220 then
            MEMORY[0x20003f20]=1
            MEMORY[0x20003f44]=math.min(4,1+math.floor(NATIVE_CALLS/55))
            MEMORY[0x20003f48]=NATIVE_CALLS*128
            MEMORY[0x20003f4c]=65536
        else MEMORY[0x20003f20]=0;LOADED=true end
    end
    if command:match('^exec 0x%x+ > ') then MEMORY[0x20003010]=0;LOADED=true end
    return 0
end
local real_tostring=tostring
tostring=function(value)
    if value==native_open then return string.format('function: 0x%x',OPEN_ADDRESS) end
    if value==native_execute then return string.format('function: 0x%x',EXEC_ADDRESS) end
    return real_tostring(value)
end
os.execute=native_execute
debug.upvalueid=function() return '0x20001000' end
local function object(parent,properties)
    local value={properties=properties}
    function value:clear_flag() end
    function value:add_flag() end
    function value:set(changes) for k,v in pairs(changes) do self.properties[k]=v end end
    function value:onevent(event,callback) if event==1 then INSTALL_CLICK=callback elseif event==2 then DELETE_CALLBACK=callback end end
    return value
end
package.preload.lvgl=function() return {
    Object=object,Label=function(parent,properties)
        table.insert(LABELS,properties.text);local value=object(parent,properties)
        if properties.height==140 then STATUS=value end;return value
    end,
    Timer=function(config)
        TIMER={cb=config.cb};function TIMER:resume()end;function TIMER:delete() self.deleted=true end;return TIMER
    end,
    HOR_RES=function()return DISPLAY_WIDTH or 212 end,VER_RES=function()return DISPLAY_HEIGHT or 520 end,
    Font=function()return 1 end,OPA=function(n)return n end,
    FLAG={SCROLLABLE=1,CLICKABLE=2},ALIGN={CENTER=1},EVENT={CLICKED=1,DELETE=2}
} end
'''

def check(path,version,build=None,identity=True,corrupt=False,cancel=False):
    metadata=json.loads((path.parent/'build-info.json').read_text())
    if 'targets' not in metadata:
        metadata['targets']=[metadata.copy()]
    packed=container.inspect(path);raw=path.read_bytes();prefix=metadata.get('resource_prefix',f"_lua/{metadata.get('firmware_key')}/")
    resources={item['name'][len(prefix):]:container.read_block(raw,item['offset'])['data'] for item in packed['files']}
    chosen=next((t for t in metadata['targets'] if t['firmware_version']==version),metadata['targets'][0])
    profile=tomllib.loads((ROOT/'firmwares'/chosen['target_id']/'profile.toml').read_text())
    model=metadata["module_model"];o66=profile["loader"]["loader_family"]=="o66-staged"
    bootstrap=f"bootstrap-{model}-{chosen['firmware_version']}.bin" if len(metadata['targets'])>1 else "bootstrap.bin"
    vm=LuaRuntime(encoding=None,unpack_returned_tuples=True)
    g=vm.globals();g[b'BOOTWORD']=struct.unpack_from('<I',resources[bootstrap])[0]
    g[b'OPEN_ADDRESS']=profile['loader']['io_open'];g[b'EXEC_ADDRESS']=profile['loader']['os_execute']
    g[b'O66']=o66
    g[b'COOPERATIVE']=profile['loader'].get('cooperative_load',False)
    display=tomllib.loads((ROOT/'devices'/profile['device']/'display.toml').read_text())
    g[b'DISPLAY_WIDTH']=display['width'];g[b'DISPLAY_HEIGHT']=display['height']
    vm.execute(STUBS)
    if o66:
        for key in ['mpu_bitmap','mpu_rnr','mpu_rbar','mpu_rlar']:
            g[b'MEMORY'][profile['loader'][key]]=15 if key=='mpu_bitmap' else 0
    if corrupt:
        name=chosen["module_file"];resources[name]=b"!"+resources[name][1:]
    for name,data in resources.items():g[b'FILES'][b'/res/'+name.encode()]=data
    if identity:
        actual_build=build if build is not None else profile['firmware_build']
        g[b'FILES'][b'/etc/build.prop']=f'ro.build.version={version}\nro.build.id={actual_build}\n'.encode()
    entry=next(item for item in packed['files'] if item['index']==packed['entry_index'])
    assert entry['name']==prefix+'main.lua'
    vm.execute(resources['main.lua'])
    assert len(g[b'WRITES'])==0 and len(g[b'COMMANDS'])==0,'injection before click'
    status=g[b'STATUS'][b'properties'][b'text'].decode()
    if identity and version in [t['firmware_version']for t in metadata['targets']]:
        assert all(t['firmware_version'] in status for t in metadata['targets']),status
    supported=identity and version in [t['firmware_version'] for t in metadata['targets']] and (o66 or build is None) and not corrupt
    g[b'INSTALL_CLICK']()
    if cancel:
        vm.execute(b'for n=1,80 do if NATIVE_CALLS>0 then break end;TIMER.cb() end')
        assert g[b'NATIVE_CALLS']>0 and not g[b'LOADED']
        g[b'DELETE_CALLBACK']()
        assert g[b'TIMER'][b'deleted'] and not g[b'LOADED']
        assert g[b'MEMORY'][profile['loader']['mpu_bitmap']]==15
        assert g[b'MEMORY'][0x20003f20]==0xfffffd9f
        return status
    vm.execute(b'for n=1,500 do if not TIMER or TIMER.deleted then break end;TIMER.cb() end')
    if supported:
        filename=chosen['module_file'];data=g[b'FILES'][b'/data/timetable/'+filename.encode()]
        assert data==resources[filename]
        assert '安装完成' in g[b'STATUS'][b'properties'][b'text'].decode()
        if profile['loader'].get('cooperative_load'):assert g[b'NATIVE_CALLS']==220
        reads=list(g[b'READS'].values())
        assert b'/res/'+bootstrap.encode() in reads
        if o66:
            assert b'/res/'+(f'stage1-{model}-{version}.bin' if len(metadata['targets'])>1 else 'stage1.bin').encode() in reads
            assert g[b'FILES'][b'/data/timetable/bootstrap.bin']==resources[bootstrap]
            assert g[b'MEMORY'][profile['loader']['mpu_bitmap']]==15
        for target in metadata['targets']:
            if target!=chosen:assert b'/res/'+target['module_file'].encode() not in reads
        assert g[b'FILES'][b'/dev/timetable']==b'R'
    else:
        assert len(g[b'COMMANDS'])==len(g[b'WRITES'])==0,'unsupported identity executed a native command'
    return status

def main():
    path=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'dist/q66/timetable-q66-installer.bin'
    metadata=json.loads((path.parent/'build-info.json').read_text())
    if 'targets' not in metadata: metadata['targets']=[metadata.copy()]
    versions=[t['firmware_version'] for t in metadata['targets']]
    for version in versions:check(path,version)
    check(path,'0.0.0');check(path,versions[0],identity=False)
    if metadata['module_model']=='n66':check(path,versions[0],cancel=True)
    if metadata['module_model']=='q66':
        check(path,versions[0],corrupt=True)
        check(path,versions[0],build='wrong-build')
    print(f"PASS packaged {metadata['module_model'].upper()} Lua: {versions}; exact per-version ELF/bootstrap/stage selection and registration; unsupported/missing version performs no writes or native commands")
    print('NSH execution, memory, VFS and display are seams; not a device injection test.')
if __name__=='__main__':main()
