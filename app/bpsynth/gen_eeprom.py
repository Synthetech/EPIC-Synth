import base64

with open('c:/SYNTH_CODE/BP_SynthProH523/WebController/js/default_eeprom_data.js', 'r') as f:
    text = f.read()

b64 = text.split('"')[1]
raw = base64.b64decode(b64)
print('Decoded EEPROM bytes:', len(raw))

# Write out as a C array header file default_eeprom.h
with open('C:/SYNTH_CODE/fm1_open/app/bpsynth/default_eeprom.h', 'w') as out:
    out.write('/* 64KB Default Virtual EEPROM */\n')
    out.write('static const uint8_t default_user_eeprom[65536] = {\n')
    for i in range(0, len(raw), 16):
        chunk = raw[i:i+16]
        hex_vals = ', '.join(f'0x{b:02x}' for b in chunk)
        out.write(f'    {hex_vals},\n')
    out.write('};\n')

print('Generated C:/SYNTH_CODE/fm1_open/app/bpsynth/default_eeprom.h!')
