"""Check the two lifetimes of LINK in the Classic C source-unit ABI."""
import re


def check_receivers(body, fatal):
    """A discarded callee restores the counted window to its owned base.

    The caller must detach all other links before its first fatal clear.
    Match a complete counted handoff to avoid exempting unrelated aliases.
    The VM contract is exercised by tests_signal_call_unwind.rxas.
    """
    rows = [row.strip() for row in body.splitlines() if row.strip()]
    receivers, windows = set(), set()
    for index, line in enumerate(rows):
        link = re.fullmatch(r'(link|reflink)\s+(r\d+),(\S+)', line)
        if not link:
            continue
        op, local, source = link.groups()
        first = int(local[1:])
        base = f'r{first - 1}'
        count = re.fullmatch(rf'load\s+{base},([1-9]\d*)', rows[index+1])
        if op != 'link' or not count:
            receivers.add(local)
            continue
        width = int(count[1])
        call = index + 2 + width
        assert call + 2 < len(rows) and source != local, ('complete receiver window', line)
        assert rows[index+2] == f'setflags {local},256', ('preserved receiver', local)
        for offset in range(1, width):
            assert re.fullmatch(rf'setflags\s+r{first+offset},(?:512|768)', rows[index+2+offset]), line
        assert re.fullmatch(rf'call\s+[^,]+,[^,]+\(\),{base}', rows[call]), ('counted call', rows[call])
        assert rows[call+1:call+3] == [f'unlink {local}', f'null {local}'], 'release window on return'
        receivers.add(source)
        windows.add(local)
    assert len(windows) == 1 and not windows.intersection(receivers), (windows, receivers)
    assert len(receivers) == 2, ('two borrowed receiver locals', receivers)
    first_clear = re.search(r'^\s*null\s+', fatal, re.M)
    assert first_clear, 'finite fatal cleanup'
    before_clear = fatal[:first_clear.start()]
    detached = set(re.findall(r'^\s*unlink\s+(\S+)\s*$', before_clear, re.M))
    assert receivers <= detached, ('detach actual receivers before fatal NULL', receivers, detached)
    return before_clear
