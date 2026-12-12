// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System.Collections.Generic;
using System.Diagnostics;

using ILCompiler.DependencyAnalysisFramework;

using Internal.TypeSystem;

namespace ILCompiler.DependencyAnalysis
{
    // NAOT-LLVM: "Delegate.Method" read on a delegate whose type the compiler doesn't know makes the target of every
    // delegate reflectable, and with it invokable through reflection: an invoke stub, and the types of its signature
    // and of its owner constructed. In a Blazor app that is over a thousand methods, because the renderer reads the
    // parameters of every event handler. With UsageBasedMetadataGenerationOptions.DelegateTargetsWithoutInvoke those
    // targets get this node instead of a ReflectedMethodNode: the metadata of the method and its entry in the
    // invoke map, so that "Delegate.Method" finds it and its name, parameters and attributes can be read, but no
    // invoke stub. Invoking the MethodInfo then throws, unless the method is also reflectable for another reason.

    /// <summary>
    /// Represents the target of a delegate that is visible to reflection through Delegate.Method, without being
    /// invokable through reflection.
    /// </summary>
    public class ReflectedDelegateTargetNode : DependencyNodeCore<NodeFactory>
    {
        private readonly MethodDesc _method;

        public ReflectedDelegateTargetNode(MethodDesc method)
        {
            Debug.Assert(method.GetCanonMethodTarget(CanonicalFormKind.Specific) == method);
            _method = method;
        }

        public MethodDesc Method => _method;

        public override IEnumerable<DependencyListEntry> GetStaticDependencies(NodeFactory factory)
        {
            Debug.Assert(!factory.MetadataManager.IsReflectionBlocked(_method.GetTypicalMethodDefinition()));

            DependencyList dependencies = new DependencyList();
            factory.MetadataManager.GetDependenciesDueToDelegateTargetReflectability(ref dependencies, factory, _method);

            MethodDesc typicalMethod = _method.GetTypicalMethodDefinition();
            if (typicalMethod != _method)
            {
                dependencies.Add(factory.ReflectedDelegateTarget(typicalMethod), "Definition of the reflectable delegate target");
            }

            return dependencies;
        }

        protected override string GetName(NodeFactory factory)
        {
            return "Reflectable delegate target (not invokable): " + _method.ToString();
        }

        public override bool InterestingForDynamicDependencyAnalysis => false;
        public override bool HasDynamicDependencies => false;
        public override bool HasConditionalStaticDependencies => false;
        public override bool StaticDependenciesAreComputed => true;
        public override IEnumerable<CombinedDependencyListEntry> GetConditionalStaticDependencies(NodeFactory factory) => null;
        public override IEnumerable<CombinedDependencyListEntry> SearchDynamicDependencies(List<DependencyNodeCore<NodeFactory>> markedNodes, int firstNode, NodeFactory factory) => null;
    }
}
