"""Prints explore.txt compactly, leaving out the unchanged test file rows."""
import sys
sys.stdout.reconfigure(encoding='utf-8')
for i, block in enumerate(open('build/explore.txt', encoding='utf-8').read().split('=== ')[2:], 1):
    lines = block.splitlines()
    print(f'#{i} {lines[0]}  {lines[1].strip()}')
    shown = []
    for line in lines[2:]:
        text = line[4:]
        if not (text.startswith('img-') or text in shown or 'Use the' in text or 'GNU GRUB' in text):
            shown.append(text)
    for text in shown[:18]:
        print('    |', text[:140])
