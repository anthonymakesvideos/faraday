import re

def clean_and_split_log(input_file, adc_output='adc_data.csv', angle_output='angle_data.csv'):
    adc_lines = []
    angle_lines = []
    
    with open(input_file, 'r', encoding='utf-8', errors='ignore') as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
                
            # Skip trash/error lines
            if '[' in line or 'TMC2209' in line or 'AS5600' in line or 'ESP_ERR' in line:
                continue
            
            # Match lines starting with ANGLE, or ADC
            if line.startswith('ANGLE,'):
                # Remove "ANGLE," prefix and keep the rest
                cleaned = line[6:]          # Remove "ANGLE,"
                angle_lines.append(cleaned)
                
            elif line.startswith('ADC,'):
                # Remove "ADC," prefix
                cleaned = line[4:]          # Remove "ADC,"
                adc_lines.append(cleaned)
    
    # Write ADC file
    with open(adc_output, 'w', encoding='utf-8', newline='') as f:
        f.write("timestamp,value\n")        # Optional header
        for line in adc_lines:
            f.write(line + '\n')
    
    # Write ANGLE file
    with open(angle_output, 'w', encoding='utf-8', newline='') as f:
        f.write("timestamp,value\n")        # Optional header
        for line in angle_lines:
            f.write(line + '\n')
    
    print(f"Done! Created:")
    print(f"   • {adc_output}  ({len(adc_lines)} rows)")
    print(f"   • {angle_output} ({len(angle_lines)} rows)")


# ========================
# Usage
# ========================
if __name__ == "__main__":
    clean_and_split_log('angle_adc_24062026_0.txt')   # Change to your actual filename