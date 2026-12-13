// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Globalization;
using System.Resources;

// NAOT-LLVM: classes generated from .resx files outside of the framework keep their messages with
// UseSystemResourceKeys, unless the project lists them in IlcResourceKeys (see UseSystemResourceKeys.csproj):
// then they return the resource keys of the listed keys, or of all keys.
internal static class ResourceClasses
{
    public static void Check()
    {
        // Not listed: the real messages.
        Expect("App message", AppResources.GetResourceString("App_Key"));
        Expect("Other message x", AppResources.FormatOther_Key("x"));

        // Listed with keys: those keys (exact or by prefix) return the key, the others their message.
        Expect("Exact_Key", KeyedResources.GetResourceString("Exact_Key"));
        Expect("Prefix_One", KeyedResources.GetResourceString("Prefix_One"));
        Expect("App message", KeyedResources.GetResourceString("App_Key"));
        Expect("Other message x", KeyedResources.FormatOther_Key("x"));

        // Listed by an assembly name with a wildcard, for every key.
        Expect("App_Key", FrameworkStrings.Resources.AllKeysResources.GetResourceString("App_Key"));
        Expect("Other_Key", FrameworkStrings.Resources.AllKeysResources.FormatOther_Key("x"));
    }

    private static void Expect(string expected, string actual)
    {
        Console.WriteLine(actual);
        if (expected != actual)
            throw new Exception($"'{actual}' instead of '{expected}'");
    }
}

// The shape of the generated resource classes (GenerateResxSource).
internal static class AppResources
{
    private static ResourceManager s_resourceManager;
    internal static ResourceManager ResourceManager => s_resourceManager ??= new ResourceManager("FrameworkStrings.Strings", typeof(AppResources).Assembly);
    internal static CultureInfo Culture { get; set; }
    internal static string GetResourceString(string resourceKey, string defaultValue = null) => ResourceManager.GetString(resourceKey, Culture) ?? defaultValue;
    internal static string FormatOther_Key(object p0) => string.Format(Culture, GetResourceString("Other_Key"), p0);
}

internal static class KeyedResources
{
    private static ResourceManager s_resourceManager;
    internal static ResourceManager ResourceManager => s_resourceManager ??= new ResourceManager("FrameworkStrings.Strings", typeof(KeyedResources).Assembly);
    internal static CultureInfo Culture { get; set; }
    internal static string GetResourceString(string resourceKey, string defaultValue = null) => ResourceManager.GetString(resourceKey, Culture) ?? defaultValue;
    internal static string FormatOther_Key(object p0) => string.Format(Culture, GetResourceString("Other_Key"), p0);
}

namespace FrameworkStrings.Resources
{
    internal static class AllKeysResources
    {
        private static ResourceManager s_resourceManager;
        internal static ResourceManager ResourceManager => s_resourceManager ??= new ResourceManager("FrameworkStrings.Strings", typeof(AllKeysResources).Assembly);
        internal static CultureInfo Culture { get; set; }
        internal static string GetResourceString(string resourceKey) => ResourceManager.GetString(resourceKey, Culture);
        internal static string FormatOther_Key(object p0) => string.Format(Culture, GetResourceString("Other_Key"), p0);
    }
}
