// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;

using Internal.Text;
using Internal.TypeSystem;
using Internal.TypeSystem.Ecma;

using Debug = System.Diagnostics.Debug;

namespace ILCompiler.DependencyAnalysis
{
    public class FieldRvaDataNode : ObjectNode, ISymbolDefinitionNode, IObjectNodeWithAlignment
    {
        private readonly EcmaField _field;
        private readonly int _swappedElementSize;

        public EcmaField Field => _field;

        // A swapped element size above 1 makes a copy of the data for a big-endian target, with the bytes of each
        // element reversed: IL data of primitive arrays and spans is little-endian.
        public FieldRvaDataNode(EcmaField field, int swappedElementSize = 1)
        {
            Debug.Assert(field.HasRva);
            _field = field;
            _swappedElementSize = swappedElementSize;
        }

        public override ObjectNodeSection GetSection(NodeFactory factory) => ObjectNodeSection.ReadOnlyDataSection;
        public override bool StaticDependenciesAreComputed => true;

        public void AppendMangledName(NameMangler nameMangler, Utf8StringBuilder sb)
        {
            sb.Append(nameMangler.GetMangledFieldName(_field));
            if (_swappedElementSize > 1)
                sb.Append("__Swapped"u8).Append(_swappedElementSize.ToStringInvariant());
        }
        public int Offset => 0;
        public override bool IsShareable => true;

        // Keep this in sync with the alignment reported from GetData.
        public int GetAlignment(NodeFactory factory)
        {
            int fieldTypePack = (_field.FieldType as MetadataType)?.GetClassLayout().PackingSize ?? 1;
            return Math.Max(factory.Target.PointerSize, fieldTypePack);
        }

        public override ObjectData GetData(NodeFactory factory, bool relocsOnly = false)
        {
            byte[] data = relocsOnly ? Array.Empty<byte>() : _field.GetFieldRvaData();
            if (_swappedElementSize > 1 && data.Length != 0)
            {
                data = (byte[])data.Clone();
                for (int i = 0; i + _swappedElementSize <= data.Length; i += _swappedElementSize)
                    Array.Reverse(data, i, _swappedElementSize);
            }
            return new ObjectData(
                data,
                Array.Empty<Relocation>(),
                GetAlignment(factory),
                new ISymbolDefinitionNode[] { this });
        }

        protected override string GetName(NodeFactory factory) => this.GetMangledName(factory.NameMangler);

#if !SUPPORT_JIT
        public override int ClassCode => -456126;

        public override int CompareToImpl(ISortableNode other, CompilerComparer comparer)
        {
            int result = comparer.Compare(_field, ((FieldRvaDataNode)other)._field);
            return result != 0 ? result : _swappedElementSize.CompareTo(((FieldRvaDataNode)other)._swappedElementSize);
        }
#endif
    }
}
