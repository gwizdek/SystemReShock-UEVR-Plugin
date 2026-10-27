"""Prints the components.json and variables.json of a BytecodeExporter folder as short text.

UAssetAPI writes every property with its type, flags and GUIDs. This script keeps only
"name = value": the component tree with each template's edited properties, the variables
with their default values, and the defaults the class sets on variables of a parent class.
Variables without a default value are left out.

Run from the repository root:
    python tools\\BytecodeExporter\\properties_to_text.py <export folder>... [--out file]
"""
import argparse
import json
import os
import sys


def soft_path(value):
    return value.get('AssetPath', {}).get('AssetName')


def struct_value(items, prop_type):
    """A struct whose members all have different names prints as {a=1, b=2}, else as a list."""
    names = [x.get('Name') for x in items]
    if 'StructPropertyData' in prop_type and None not in names and len(set(names)) == len(names):
        return '{' + ', '.join(f"{x['Name']}={value(x)}" for x in items) + '}'
    return '[' + ', '.join(str(value(x)) for x in items) + ']'


def plain_value(v):
    if isinstance(v, dict) and 'AssetPath' in v:
        return soft_path(v)
    if isinstance(v, dict):
        return {k: plain_value(x) for k, x in v.items() if not k.startswith('$')}
    if isinstance(v, list) and v and isinstance(v[0], dict) and '$type' in v[0]:
        return '[' + ', '.join(str(value(x)) for x in v) + ']'
    if isinstance(v, list):
        return [plain_value(x) for x in v]
    return v


def value(prop):
    """The value of one UAssetAPI property, as short as it can be written."""
    prop_type = prop.get('$type', '')
    v = prop.get('Value')
    if 'EnumValue' in prop:
        return prop['EnumValue']
    if 'Object' in prop:
        return prop['Object'] or v
    if 'TextPropertyData' in prop_type:
        return prop.get('CultureInvariantString') or v
    if isinstance(v, list) and v and isinstance(v[0], dict) and '$type' in v[0]:
        return struct_value(v, prop_type)
    return plain_value(v)


def print_properties(props, indent):
    for prop in props or []:
        print(f"{indent}{prop.get('Name')} = {value(prop)}")


def print_node(node, indent=''):
    component_class = node['ComponentClass'].rsplit('.', 1)[-1]
    parent, socket = node.get('ParentComponentOrVariableName'), node.get('AttachToName')
    print(f"{indent}- {node['VariableName']} : {component_class}  (parent={parent}, socket={socket})")
    print_properties(node['Template'].get('Properties'), indent + '    ')
    for child in node.get('ChildNodes', []):
        print_node(child, indent + '  ')


def print_components(folder):
    path = os.path.join(folder, 'components.json')
    if not os.path.exists(path):
        return
    with open(path, encoding='utf-8') as f:
        components = json.load(f)
    print('components:')
    for node in components.get('SimpleConstructionScript', []):
        print_node(node, '  ')
    for other in components.get('OtherComponents', []):
        if other.get('Properties'):
            print(f"  - [other] {other['Name']} : {other['Class'].rsplit('.', 1)[-1]}")
            print_properties(other['Properties'], '      ')


def print_variables(folder):
    path = os.path.join(folder, 'variables.json')
    if not os.path.exists(path):
        return
    with open(path, encoding='utf-8') as f:
        variables = json.load(f)
    print('variables:')
    for var in variables.get('Variables', []):
        default = var.get('DefaultValue')
        if default is not None:
            print(f"    {var['Name']} = {value(default) if isinstance(default, dict) else default}")
    print('inherited defaults:')
    print_properties(variables.get('InheritedDefaults'), '    ')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folders', nargs='+', help='export folders')
    parser.add_argument('--out', help='write to this UTF-8 file instead of standard output')
    options = parser.parse_args()
    sys.stdout = open(options.out, 'w', encoding='utf-8') if options.out else sys.stdout
    sys.stdout.reconfigure(encoding='utf-8')
    for folder in options.folders:
        print('=' * 10, os.path.basename(os.path.normpath(folder)))
        print_components(folder)
        print_variables(folder)
        print()


if __name__ == '__main__':
    main()
