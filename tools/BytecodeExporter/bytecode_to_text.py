"""Prints BytecodeExporter .bytecode files as short pseudo-code, one statement per line.

The exporter writes the Script array of each function as KismetSerializer JSON, which is
exact but long. This script prints one line per statement, prefixed by its offset, so that
jumps ("goto 358") can be followed by eye. Names keep the exporter's spelling.

How to read the output:
- this.X is an instance variable, default.X a class default, frame.X a persistent frame variable.
- A call to a function with the function's own name is the parent call (Super).
- push_flow / pop_flow are the Blueprint execution stack: pop_flow returns to the last pushed offset.

Run from the repository root:
    python tools\\BytecodeExporter\\bytecode_to_text.py <export folder or .bytecode files>... [--out file]
A folder prints all its .bytecode files, sorted by name.
"""
import argparse
import glob
import json
import os
import sys


def short_path(path):
    """'/Script/Engine.Actor' -> 'Actor'. Plain names stay as they are."""
    if not isinstance(path, str):
        return str(path)
    return path.rsplit('.', 1)[-1] if '/' in path else path


def args(params):
    return ', '.join(expr(p) for p in params or [])


def struct_const(o):
    values = [expr(v[0]) if isinstance(v, list) and v else expr(v) for v in o['Properties'].values()]
    return short_path(o['Struct']) + '{' + ', '.join(values) + '}'


def switch_value(o):
    cases = '; '.join(expr(c['CaseValue']) + ': ' + expr(c['CaseResult']) for c in o['Cases'])
    return f"switch({expr(o['Expression'])}){{{cases}; default: {expr(o['DefaultResult'])}}}"


def transform_const(o):
    t, r, s = o['Translation'], o['Rotation'], o['Scale']
    return (f"T(loc=({t['X']:g},{t['Y']:g},{t['Z']:g}), quat=({r['X']:g},{r['Y']:g},{r['Z']:g},{r['W']:g}), "
            f"scale=({s['X']:g},{s['Y']:g},{s['Z']:g}))")


def context(o):
    separator = '::' if o['Inst'] == 'ClassContext' else '.'
    return expr(o['Context']) + separator + expr(o['Expression']).replace('this.', '')


EXPRESSIONS = {
    'LocalVariable': lambda o: o['Variable Name'],
    'LocalOutVariable': lambda o: o['Variable Name'],
    'InstanceVariable': lambda o: 'this.' + o['Variable Name'],
    'DefaultVariable': lambda o: 'default.' + o['Variable Name'],
    'IntConst': lambda o: repr(o['Value']),
    'ByteConst': lambda o: repr(o['Value']),
    'FloatConst': lambda o: repr(o['Value']),
    'StringConst': lambda o: repr(o['Value']),
    'NameConst': lambda o: repr(o['Value']),
    'TextConst': lambda o: 'T' + repr(o.get('SourceString')),
    'True': lambda o: 'true',
    'False': lambda o: 'false',
    'NoObject': lambda o: 'null',
    'NoInterface': lambda o: 'null',
    'Nothing': lambda o: '',
    'Self': lambda o: 'self',
    'ObjectConst': lambda o: '<' + short_path(o['Object']) + '>',
    'VectorConst': lambda o: f"V({o['X']:g},{o['Y']:g},{o['Z']:g})",
    'RotationConst': lambda o: f"R({o['Pitch']:g},{o['Yaw']:g},{o['Roll']:g})",
    'TransformConst': transform_const,
    'SoftObjectConst': lambda o: 'soft(' + expr(o['Value']) + ')',
    'StructConst': struct_const,
    'ArrayConst': lambda o: '[' + args(o['Values']) + ']',
    'ArrayGetByRef': lambda o: f"{expr(o['ArrayExpression'])}[{expr(o['IndexExpression'])}]",
    'CallMath': lambda o: f"{short_path(o['ContextClass'])}::{o['Function']}({args(o['Parameters'])})",
    'FinalFunction': lambda o: f"{short_path(o['Function'])}({args(o['Parameters'])})",
    'LocalFinalFunction': lambda o: f"{short_path(o['Function'])}({args(o['Parameters'])})",
    'VirtualFunction': lambda o: f"{short_path(o['Function'])}({args(o['Parameters'])})",
    'LocalVirtualFunction': lambda o: f"{o['FunctionName']}({args(o['Parameters'])})",
    'Context': context,
    'ClassContext': context,
    'InterfaceContext': lambda o: expr(o['Expression']),
    'StructMemberContext': lambda o: expr(o['StructExpression']) + '.' + o['Property Name'],
    'DynamicCast': lambda o: f"Cast<{short_path(o['Class'])}>({expr(o['Expression'])})",
    'MetaCast': lambda o: f"ClassCast<{short_path(o['Class'])}>({expr(o['Expression'])})",
    'ObjToInterfaceCast': lambda o: f"ICast<{short_path(o['InterfaceClass'])}>({expr(o['Expression'])})",
    'PrimitiveCast': lambda o: f"{o['CastType']}({expr(o['Expression'])})",
    'SwitchValue': switch_value,
}

STATEMENTS = {
    'Let': lambda o: f"{expr(o['Variable'])} = {expr(o['Expression'])}",
    'LetBool': lambda o: f"{expr(o['Variable'])} = {expr(o['Expression'])}",
    'LetObj': lambda o: f"{expr(o['Variable'])} = {expr(o['Expression'])}",
    'LetValueOnPersistentFrame': lambda o: f"frame.{o['Property Name']} = {expr(o['Expression'])}",
    'JumpIfNot': lambda o: f"if not ({expr(o['Condition'])}) goto {o['Offset']}",
    'Jump': lambda o: f"goto {o['Offset']}",
    'ComputedJump': lambda o: f"goto [{expr(o['OffsetExpression'])}]",
    'PushExecutionFlow': lambda o: f"push_flow {o['Offset']}",
    'PopExecutionFlow': lambda o: 'pop_flow',
    'PopExecutionFlowIfNot': lambda o: f"pop_flow if not ({expr(o['Condition'])})",
    'Return': lambda o: 'return ' + expr(o['Expression']),
    'EndOfScript': lambda o: 'end',
    'BindDelegate': lambda o: f"{expr(o['Delegate'])} = bind({expr(o['Object'])}, {o['FunctionName']})",
    'AddMulticastDelegate': lambda o: f"{expr(o['MulticastDelegate'])} += {expr(o['Delegate'])}",
    'RemoveMulticastDelegate': lambda o: f"{expr(o['MulticastDelegate'])} -= {expr(o['Delegate'])}",
    'CallMulticastDelegate': lambda o: f"broadcast {expr(o['Delegate'])}({args(o['Parameters'])})",
    'SetArray': lambda o: f"{expr(o['LeftSideExpression'])} = [{args(o['Values'])}]",
}


def unknown(o):
    """An instruction without a rule above: its kind and the start of its JSON."""
    rest = json.dumps({k: v for k, v in o.items() if k != 'Inst'})
    return '{' + o.get('Inst', '?') + ' ' + rest[:200] + '}'


def expr(o):
    if o is None:
        return '?'
    return EXPRESSIONS.get(o.get('Inst'), unknown)(o)


def statement(o):
    return STATEMENTS.get(o['Inst'], expr)(o)


def print_function(path):
    with open(path, encoding='utf-8') as f:
        function = json.load(f)
    params = ', '.join(p['Name'] + ':' + p['Type'].replace('Property', '') for p in function.get('Parameters', []))
    print(f"### {function['Name']}({params})  [{function.get('FunctionFlags', '')}]")
    script = function.get('Script')
    if not isinstance(script, list):
        print('    ', script)
        return
    for s in script:
        print(f"  {s.get('StatementIndex', ''):>5}: {statement(s)}")
    print()


def bytecode_files(paths):
    for path in paths:
        if os.path.isdir(path):
            yield from sorted(glob.glob(os.path.join(path, '*.bytecode')))
        else:
            yield path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('paths', nargs='+', help='export folders or .bytecode files')
    parser.add_argument('--out', help='write to this UTF-8 file instead of standard output')
    options = parser.parse_args()
    sys.stdout = open(options.out, 'w', encoding='utf-8') if options.out else sys.stdout
    sys.stdout.reconfigure(encoding='utf-8')
    for path in bytecode_files(options.paths):
        print_function(path)


if __name__ == '__main__':
    main()
