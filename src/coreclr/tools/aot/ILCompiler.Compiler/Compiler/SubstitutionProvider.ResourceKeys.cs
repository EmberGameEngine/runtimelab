// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using Internal.TypeSystem;
using Internal.TypeSystem.Ecma;

namespace ILCompiler
{
    // NAOT-LLVM: UseSystemResourceKeys makes the framework's SR classes return resource keys instead of
    // messages, which keeps ResourceManager and the resources out of the app. Classes generated from .resx
    // files that aren't SR (for example Blazor's routing resources) look their messages up regardless, and
    // keep all of ResourceManager. With the switch on, their lookup returns the key too.
    public partial class SubstitutionProvider
    {
        // Matches "static string GetResourceString(string key[, string defaultValue])" on a type that also has
        // "static ResourceManager ResourceManager { get; }", the shape of the generated resource classes.
        private bool IsResourceStringLookupReturningKey(EcmaMethod method)
        {
            if (ShouldInlineResourceStrings)
                return false;

            if (method.Name != "GetResourceString"u8)
                return false;

            MethodSignature signature = method.Signature;
            if (!signature.IsStatic || signature.Length is < 1 or > 2 || !signature.ReturnType.IsString)
                return false;

            for (int i = 0; i < signature.Length; i++)
            {
                if (!signature[i].IsString)
                    return false;
            }

            // The framework's SR classes already handle the switch themselves.
            if (method.OwningType is not EcmaType owningType || owningType.Name == "SR"u8)
                return false;

            MethodDesc resourceManagerGetter = owningType.GetMethod("get_ResourceManager"u8, null);
            return resourceManagerGetter != null
                && resourceManagerGetter.Signature is { IsStatic: true, Length: 0 } getterSignature
                && getterSignature.ReturnType is MetadataType resourceManagerType
                && resourceManagerType.Name == "ResourceManager"u8
                && resourceManagerType.Namespace == "System.Resources"u8;
        }
    }
}
