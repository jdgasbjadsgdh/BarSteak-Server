"""Check barsteak_client.cpp's pinned addresses against the real Windows client.

usage: verify_offline.py <barsteak_client.dll> <mvmmoclient.exe>

Every A:: constant must be the named symbol in the executable's COFF table,
every hook's expected entry bytes must equal the file's bytes, the vtable slots
and delta binding sites must hold what the module expects, and the DLL must be
PE32 i386 exporting barsteak_init. Runs on macOS; launches nothing.
"""
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, 'barsteak_client.cpp')
# constant -> demangled symbol (prefix match up to the parameter list)
SYMBOLS = {
    'ClientWorld_getObjs': 'ClientWorld::getObjs(', 'ClientWorld_writeState': 'ClientWorld::writeState(', 'ClientWorld_player': 'ClientWorld::player(',
    'MapInfo_getTouching': 'MapInfo::getTouching(', 'ForeignSubWorld_handleCreate': 'ForeignSubWorld::handleCreate(',
    'ForeignSubWorld_getObj': 'SubWorldImpl<ForeignObject>::getObj(unsigned int)', 'ObjSet_insert': 'std::pair<std::__detail::_Node_iterator<WorldObject*, true, false>, bool> std::_Hashtable<WorldObject*, WorldObject*',
    'PC_modifyHitpoints': 'PlayerCharacter::modifyHitpoints(', 'PC_modifyAmmo': 'PlayerCharacter::modifyAmmo(', 'PC_canBeDamaged': 'PlayerCharacter::canBeDamaged(',
    'PC_updateProps': 'PlayerCharacter::updateProps(', 'PC_doDamage': 'PlayerCharacter::doDamage(', 'Player_slottedCharProps': 'Player::slottedCharProps(',
    'WO_getBoxes': 'WorldObject::getBoxes(', 'Label_setColor': 'Label::setColor(', 'Label_setText': 'Label::setText(',
    'TextButton_ctor': 'TextButton::TextButton(char const*, int, unsigned int, char const*)', 'TextButton_setSelected': 'TextButton::setSelected(',
    'Container_addChild': 'UIElementContainer::addChild(', 'GameClient_exitClient': 'GameClient::exitClient(',
    'GameClient_doClientPlayerCommand': 'GameClient::doClientPlayerCommand(', 'GameService_get': 'GameService::get(',
    'SteamGameService_setUsername': 'SteamGameService::setUsername(', 'SC_send0': 'ServerConnection::sendMessage(MessageType)',
    'SC_send': 'ServerConnection::sendMessage(MessageType, google::protobuf::MessageLite const&)',
    'AnimatedImage_drawRect': 'AnimatedImage::drawRect(', 'Image_drawRect': 'Image::drawRect(', 'FrameElement_ctor': 'FrameElement::FrameElement()',
    'FrameElement_draw': 'FrameElement::draw(', 'TextureManager_get': 'TextureManager::get()', 'TextureManager_find': 'TextureManager::find(',
    'ChatWindow_ChatLine': 'ChatWindow::ChatLine::ChatLine(', 'ChatWindow_clear': 'ChatWindow::clearChatLines(', 'ChatWindow_redraw': 'ChatWindow::redraw(',
    'WorldView_getNameTexture': 'WorldView::getNameTexture(', 'TextTexture_setColor': 'TextTexture::setColor(',
    'UserLinks_get': 'UserLinks::get(', 'UserLinks_lookup': 'UserLinks::lookup(', 'colorUtil_desaturate': 'colorUtil::desaturate(',
    'MainMenu_setSelected': 'MainMenu::setSelected(', 'MainMenu_selectedDown': 'MainMenu::selectedDown(', 'MainMenu_selectedUp': 'MainMenu::selectedUp(',
    'MainMenu_positionElements': 'MainMenu::positionElements(', 'MainMenu_showError': 'MainMenu::showError(', 'MainMenu_refresh': 'MainMenu::refresh(',
    'MainMenu_showWarnings': 'MainMenu::showWarnings(', 'MainMenu_sendLoginRequest': 'MainMenu::sendLoginRequest(',
    'MainMenu_handlePlayButton': 'MainMenu::handlePlayButton(', 'MainMenu_handleAddedToStage': 'MainMenu::handleAddedToStage(', 'UIElement_update': 'UIElement::update(',
    'ChatLog_ctor': 'ChatLog::ChatLog()', 'ChatLog_dtor': 'ChatLog::~ChatLog()', 'ChatLog_addMessage': 'ChatLog::addMessage(',
    'HitNumberGraphic_ctor': 'HitNumberGraphic::HitNumberGraphic(WorldView*, short, WorldObject*, int, bool, bool, unsigned int, int, int, int)',
    'ClientWorld_handleRemoveObj': 'ClientWorld::handleRemoveObj(WorldObject*, DestroyReason)',
    'FileUtil_readFile': 'FileUtil::readFile(char const*, std::',
    'TextureLoader_guard': 'guard variable for TextureLoader::get()::textureLoader',
    'TextureLoader_instance': 'TextureLoader::get()::textureLoader', 'TextureLoader_get': 'TextureLoader::get()',
    'TextureRequest_ctor': 'TextureLoader::TextureRequest::TextureRequest(PVidDescription const&)',
    'TextureRequest_run': 'TextureLoader::TextureRequest::run()', 'PVidDescription_ctor': 'PVidDescription::PVidDescription()',
    'RequestVector_grow': 'void std::vector<TextureLoader::TextureRequest*, std::allocator<TextureLoader::TextureRequest*> >::_M_emplace_back_aux<TextureLoader::TextureRequest* const&>(',
    'TextureLoader_loadCurrent': 'TextureLoader::loadCurrent(char const*)', 'TextureManager_dropTextures': 'TextureManager::dropTextures(char const*)',
    'String_assign': 'std::string::assign(char const*, unsigned int)',
    'WorldView_getObjectZ': 'WorldView::getObjectZ(', 'WorldView_drawAnimatedImage': 'WorldView::drawAnimatedImage(', 'WorldView_drawObject': 'WorldView::drawObject(',
    'WorldView_draw': 'WorldView::draw(int)', 'WorldClient_killed': 'WorldClient::handlePlayerCharacterKilled(', 'WorldClient_updateInput': 'WorldClient::updateInput(',
    'WorldClient_handleServerDelta': 'WorldClient::handleServerDelta(', 'XDL_QueryTexture': 'XDL_QueryTexture(', 'XDL_FillTri': 'XDL_FillTri(',
    'XDL_DrawTexture': 'XDL_DrawTexture(', 'XDL_LoadTextureFile': 'XDL_LoadTextureFile(', 'XDL_DestroyTexture': 'XDL_DestroyTexture(',
    'XDL_DrawLine': 'XDL_DrawLine(', 'PlayerText_ctor': 'PlayerText::PlayerText()', 'AccountProperties_ctor': 'AccountProperties::AccountProperties()',
    'AccountProperties_dtor': 'AccountProperties::~AccountProperties()', 'CharacterProperties_ctor': 'CharacterProperties::CharacterProperties()',
    'CharacterProperties_dtor': 'CharacterProperties::~CharacterProperties()', 'TimePasses_ctor': 'TimePasses::TimePasses()', 'TimePasses_dtor': 'TimePasses::~TimePasses()',
    'String_ctor': 'std::basic_string<char, std::char_traits<char>, std::allocator<char> >::basic_string(char const*, std::allocator<char> const&)',
    'String_dtor': 'std::basic_string<char, std::char_traits<char>, std::allocator<char> >::~basic_string()',
    'OperatorNew': 'operator new(unsigned int)', 'OperatorDelete': 'operator delete(void*)',
    'Stage_Run': 'Stage::Run()', 'WorldClient_doTimePasses': 'WorldClient::doTimePasses()',
    'Settings_get': 'Settings::get()', 'Settings_getOption': 'Settings::getOption(char const*)',
    'NowMS_start': 'TimeUtil::offset_', 'NowMS_frequency': 'TimeUtil::frequency_', 'flags_tmult': 'flags::tmult',
    'TimeUtil_NowMS': 'TimeUtil::NowMS()', 'Settings_setOption': 'Settings::setOption(char const*, bool)',
    'GraphicsOptions_ctor': 'GraphicsOptions::GraphicsOptions()', 'GraphicsOptions_addCheckbox': 'GraphicsOptions::addCheckbox(char const*, char const*, int)',
    'GraphicsOptions_refresh': 'GraphicsOptions::refresh()', 'GraphicsOptions_reset': 'GraphicsOptions::handleResetToDefaults()',
    # the Graphics menu's Motion Blur row (blur_row; the key master's window uses them too)
    'DialogButton_ctor': 'DialogButton::DialogButton(', 'Label_ctor5': 'Label::Label(char const*, char const*, int, unsigned int, int)',
}
VTABLES = {'VT_PlayerCharacter': 'PlayerCharacter', 'VT_Wildfire': 'Wildfire', 'VT_Duskwing': 'Duskwing', 'VT_Ironclad': 'Ironclad',
           'VT_Fabricator': 'Fabricator', 'VT_Loot': 'Loot', 'VT_Chest': 'Chest'}


def fail(message):
    print('FAIL', message)
    global failures
    failures += 1


failures = 0


def main(dll, exe):
    source = open(SOURCE, encoding='utf-8').read()
    constants = {m.group(1): int(m.group(2), 16) for m in re.finditer(r'\b(\w+) = (0x[0-9a-f]+)', source)}
    data = open(exe, 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    machine, nsec, stamp = struct.unpack_from('<HHI', data, pe + 4)
    opt = struct.unpack_from('<H', data, pe + 20)[0]
    base, image_size = struct.unpack_from('<I', data, pe + 24 + 28)[0], struct.unpack_from('<I', data, pe + 24 + 56)[0]
    sections = [struct.unpack_from('<8sIIII', data, pe + 24 + opt + n * 40) for n in range(nsec)]

    def raw(va, n):
        rva = va - base
        for _, vsize, start, rsize, offset in sections:
            if start <= rva < start + rsize:
                return data[offset + rva - start:offset + rva - start + n]
        raise ValueError('unmapped %#x' % va)

    if machine != 0x14c or base != 0x400000 or stamp != constants['TimeDateStamp'] or image_size != constants['SizeOfImage']:
        fail('executable header differs from the pinned build')
    names = {}
    out = subprocess.run(['i686-w64-mingw32-nm', '-C', exe], capture_output=True, text=True, check=True).stdout
    for line in out.split('\n'):
        m = re.match(r'([0-9a-f]{8}) [TtRrDdBb] (.*)', line)
        if m and not m.group(2).startswith(('.text', '.rdata', '.data', '.bss')):
            names.setdefault(int(m.group(1), 16), []).append(m.group(2))
    for constant, symbol in SYMBOLS.items():
        if constant not in constants:
            fail('constant missing from source: ' + constant); continue
        if not any(n.startswith(symbol) for n in names.get(constants[constant], [])):
            fail('%s = %#x is %s, expected %s' % (constant, constants[constant], names.get(constants[constant]), symbol))
    for constant, cls in VTABLES.items():
        if not any(n == 'vtable for ' + cls for n in names.get(constants[constant] - 8, [])):
            fail('%s is not the address point of vtable for %s' % (constant, cls))
    for slot, function in (('VT_MainMenu_update', 'UIElement_update'), ('VT_MainMenu_added', 'MainMenu_handleAddedToStage')):
        if struct.unpack('<I', raw(constants[slot], 4))[0] != constants[function]:
            fail('%s does not hold %s' % (slot, function))
    hooks = re.findall(r'hook\("([^"]+)", A::(\w+), B\{([^}]*)\}', source)
    for name, constant, values in hooks:
        expected = bytes(int(v, 16) for v in values.split(','))
        if raw(constants[constant], len(expected)) != expected:
            fail('hook %s: entry bytes differ' % name)
        # whole instructions only, no relative operands
        dis = subprocess.run(['i686-w64-mingw32-objdump', '-d', '--start-address=%#x' % constants[constant],
                              '--stop-address=%#x' % (constants[constant] + len(expected)), exe], capture_output=True, text=True).stdout
        size = sum(len(m.group(1).split()) for m in re.finditer(r'^\s+[0-9a-f]+:\t((?:[0-9a-f]{2} )+)', dis, re.M))
        if size != len(expected) or re.search(r'\t(call|j[a-z]+|loop)', dis):
            fail('hook %s: prologue copy is not whole, position-independent instructions' % name)
    print('hooks checked:', len(hooks))
    sites = re.search(r'DeltaBindSites\[3\] = \{([^}]*)\}', source).group(1)
    for site in (int(s, 16) for s in sites.split(',')):
        if raw(site, 7) != bytes.fromhex('c745d4') + struct.pack('<I', constants['WorldClient_handleServerDelta']):
            fail('delta binding site %#x differs' % site)
    if raw(constants['ConnectCompare'], 6) != bytes.fromhex('837d08030f84'):
        fail('connect compare differs')
    if raw(constants['MainMenu_sendLoginRequest'], 3) != b'\x55\x89\xe5' or raw(constants['MainMenu_showWarnings'], 3) != b'\x55\x89\xe5':
        fail('login/warnings entries differ')
    imports = subprocess.run(['i686-w64-mingw32-objdump', '-p', exe], capture_output=True, text=True, check=True).stdout
    if not re.search(r'DLL Name: SDL2_image\.dll(?:\n[^\n]*?)*?\n\s*%08x\s+\S+\s+\S+\s+IMG_Load\n' % (constants['IMG_Load_slot'] - base), imports):
        fail('IMG_Load_slot is not the import slot of SDL2_image IMG_Load')
    # Client add-on overlays (../addon_overlay.h): the paths the module's
    # readFile and IMG_Load hooks see. TextureLoader's constructor reads
    # "data/texture/dataVersion.bpb" through FileUtil::readFile; a request's
    # descriptor goes XDL_LoadTextFile -> "data/" + path -> FileUtil::readFile
    # and each page XDL_LoadTextureFile -> "data/" + path -> the IMG_Load slot.
    def va_of(text):
        offset = data.find(text)
        for _, vsize, start, rsize, raw_offset in sections:
            if offset >= 0 and raw_offset <= offset < raw_offset + rsize:
                return base + start + offset - raw_offset
        return None
    starts = sorted(names)
    def body(symbol):
        found = [a for a in starts if any(n.startswith(symbol) for n in names[a])]
        if not found: return ''
        end = next((a for a in starts if a > found[0]), found[0] + 4096)
        return subprocess.run(['i686-w64-mingw32-objdump', '-d', '--start-address=%#x' % found[0], '--stop-address=%#x' % end, exe],
                              capture_output=True, text=True).stdout
    version_va, data_va = va_of(b'data/texture/dataVersion.bpb\0'), va_of(b'\0data/\0')
    data_va = data_va + 1 if data_va is not None else None
    read = '%x <__ZN8FileUtil8readFile' % constants['FileUtil_readFile']
    loader, text, texture, run = (body('TextureLoader::TextureLoader()'), body('XDL_LoadTextFile('), body('XDL_LoadTextureFile('),
                                  body('TextureLoader::TextureRequest::run()'))
    if version_va is None or ('$%#x' % version_va) not in loader or read not in loader:
        fail('add-on overlay: TextureLoader() does not read data/texture/dataVersion.bpb through FileUtil::readFile')
    if data_va is None or ('$%#x' % data_va) not in text or read not in text:
        fail('add-on overlay: XDL_LoadTextFile does not read "data/" + path through FileUtil::readFile')
    if ('$%#x' % data_va) not in texture or ('call   *%#x' % constants['IMG_Load_slot']) not in texture:
        fail('add-on overlay: XDL_LoadTextureFile does not load "data/" + path through the IMG_Load slot')
    if '<__Z16XDL_LoadTextFile' not in run or '<__Z19XDL_LoadTextureFile' not in run:
        fail('add-on overlay: TextureRequest::run does not load through XDL_LoadTextFile and XDL_LoadTextureFile')
    print('add-on overlay paths checked: dataVersion %#x, "data/" %#x' % (version_va or 0, data_va or 0))
    # The Derelict's art (draw_derelict_image): XDL_CreateWindow stores
    # SDL_GL_GetProcAddress(<name>) in each GL slot the module calls, and
    # XDL_LoadTextureFile hands the IMG_Load slot's surface to
    # internalAddTexture, frees it and calls done(id, user) itself.
    window = body('XDL_CreateWindow(')
    for constant, gl in (('GL_ActiveTexture_slot', b'glActiveTexture'), ('GL_BindTexture_slot', b'glBindTexture'), ('GL_TexParameteri_slot', b'glTexParameteri')):
        name_va = va_of(b'\0' + gl + b'\0')
        if name_va is None or not re.search(r'movl\s+\$%#x,\(%%esp\)\n(?:.*\n){1,6}?.*mov\s+%%eax,%#x\n' % (name_va + 1, constants[constant]), window):
            fail('%s is not where XDL_CreateWindow keeps %s' % (constant, gl.decode()))
    if '<__ZL18internalAddTexturejP11SDL_Surface>' not in texture or 'call   *0xc(%ebp)' not in texture:
        fail('XDL_LoadTextureFile does not add the surface and call done(id, user) itself')
    print('Derelict art calls checked')
    # The add-on after a late start (late_addon_tick): the layout and calls it
    # relies on, as loadInternal, checkDone, TextureRequest and addTexture use them.
    def has(text, *patterns):
        return all(re.search(p, text) for p in patterns)
    c = constants
    getter, ctor, run_body = body('TextureLoader::get()'), body('TextureLoader::TextureRequest::TextureRequest('), body('TextureLoader::TextureRequest::run()')
    check, internal, add = body('TextureLoader::checkDone()'), body('TextureLoader::loadInternal('), body('TextureManager::addTexture(')
    image_loaded, desc_loaded = body('TextureLoader::imageLoaded('), body('TextureLoader::descLoaded(')
    conflicting = va_of(b'Conflicting vid: \0')
    load_text = [a for a in starts if any(n.startswith('XDL_LoadTextFile(') for n in names[a])]
    late = [
        ('TextureLoader::get returns TextureLoader_instance', has(getter, r'mov\s+\$%#x,%%eax' % c['TextureLoader_instance'], r'cmpb\s+\$0x0,%#x' % c['TextureLoader_guard'])),
        ('TextureRequest(PVidDescription const&): new(0x40), PVidDescription(), CopyFrom, kept at +0, ret $4',
         has(ctor, r'movl\s+\$0x40,\(%esp\)', r'call\s+%x ' % c['OperatorNew'], r'call\s+%x ' % c['PVidDescription_ctor'], r'mov\s+%eax,\(%ecx\)', r'ret\s+\$0x4')),
        ('loadInternal: new(4) + TextureRequest + push to +0x1c/+0x20, grow +0x18, run()',
         has(internal, r'movl\s+\$0x4,\(%esp\)', r'call\s+%x ' % c['TextureRequest_ctor'], r'mov\s+0x1c\(%ecx\),%eax', r'cmp\s+0x20\(%ecx\),%eax',
             r'lea\s+0x18\(%eax\),%ecx', r'call\s+%x ' % c['RequestVector_grow'], r'call\s+%x ' % c['TextureRequest_run'])),
        ('run: XDL_LoadTextFile and XDL_LoadTextureFile', bool(load_text) and has(run_body, r'call\s+%x ' % load_text[0], r'call\s+%x ' % c['XDL_LoadTextureFile'])),
        ('checkDone: requests +0x18/+0x1c, texture +0x24 and pages +0x28/+0x2c, addTexture, callbacks +0x4/+0x8',
         has(check, r'mov\s+0x18\(%eax\),%ecx', r'mov\s+0x1c\(%eax\),%ebx', r'mov\s+0x24\(%edx\),%eax', r'mov\s+0x28\(%edx\),%eax',
             r'mov\s+0x2c\(%edx\),%edx', r'mov\s+0x4\(%ecx\),%eax', r'mov\s+0x8\(%ecx\),%ecx', r'mov\s+%eax,0x1c\(%ebx\)')),
        ('imageLoaded and descLoaded call checkDone', '47bda0' in image_loaded and '47bda0' in desc_loaded),
        ('addTexture: the Conflicting vid check', conflicting is not None and ('$%#x' % conflicting) in add),
        ('TextureManager::find: the name map at +0xc, a node\'s value at +8 (name_slot)',
         has(body('TextureManager::find(char const*)'), r'lea\s+0xc\(%esi\),%ecx', r'mov\s+0x8\(%ebx\),%eax')),
        ('XDL_DestroyTexture deletes the GL texture (the hats stand-ins)', '*0x6af144' in body('XDL_DestroyTexture(')),
    ]
    for what, ok in late:
        if not ok: fail('late add-on: ' + what)
    print('late add-on calls checked: %d' % len(late))
    dump = subprocess.run(['i686-w64-mingw32-objdump', '-p', dll], capture_output=True, text=True, check=True).stdout
    if 'barsteak_init' not in dump or 'barsteak_start' not in dump or 'barsteak_start@' in dump or 'file format pei-i386' not in subprocess.run(
            ['i686-w64-mingw32-objdump', '-f', dll], capture_output=True, text=True).stdout:
        fail('DLL is not PE32 i386 exporting barsteak_init')
    print('symbols checked:', len(SYMBOLS) + len(VTABLES))
    if failures:
        print('%d failure(s)' % failures)
        sys.exit(1)
    print('Offline verification passed against', os.path.basename(exe))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
