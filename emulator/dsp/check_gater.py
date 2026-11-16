import re

with open('C:/SYNTH_CODE/EPIC2/emulator/dsp/user_presets_backup.h', 'r') as f:
    text = f.read()

m = re.findall(r'\{\s*([0-9,\s]+)\s*\}', text)

for idx, p_str in enumerate(m):
    vals = [int(x.strip()) for x in p_str.split(',') if x.strip()]
    name = "".join([chr(vals[i]) for i in range(10) if vals[i] >= 32 and vals[i] <= 126])
    gater_sw = vals[123]
    gater_size = vals[127]
    tempo = vals[122]
    pattern_lsb = vals[125]
    pattern_msb = vals[126]
    pattern = (pattern_msb << 8) | pattern_lsb
    if gater_sw > 0:
        print(f"[{idx+1}] '{name.strip()}': Gater ON, size={gater_size}, tempo={tempo}, pattern=0x{pattern:04X}")
