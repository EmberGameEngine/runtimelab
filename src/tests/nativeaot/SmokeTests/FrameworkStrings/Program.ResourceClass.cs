// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Globalization;
using System.Resources;

// NAOT-LLVM: with UseSystemResourceKeys, a class generated from a .resx file that isn't SR (the shape of
// Blazor's routing resources) returns resource keys too, instead of looking messages up with a ResourceManager.
// The assembly has no resources by that name, so a real lookup would throw.
internal static class GeneratedResources
{
    private static ResourceManager s_resourceManager;

    internal static ResourceManager ResourceManager => s_resourceManager ??= new ResourceManager("FrameworkStrings.Missing", typeof(GeneratedResources).Assembly);

    internal static CultureInfo Culture { get; set; }

    internal static string GetResourceString(string resourceKey, string defaultValue = null) => ResourceManager.GetString(resourceKey, Culture) ?? defaultValue;

    internal static string TemplateRoute_InvalidRouteTemplate => GetResourceString("TemplateRoute_InvalidRouteTemplate");

    internal static string FormatTemplateRoute_InvalidLiteral(object p0) => string.Format(Culture, GetResourceString("TemplateRoute_InvalidLiteral"), p0);

    public static void Check()
    {
        Console.WriteLine(TemplateRoute_InvalidRouteTemplate);
        if (TemplateRoute_InvalidRouteTemplate != "TemplateRoute_InvalidRouteTemplate")
            throw new Exception(TemplateRoute_InvalidRouteTemplate);

        string formatted = FormatTemplateRoute_InvalidLiteral("x");
        Console.WriteLine(formatted);
        if (formatted != "TemplateRoute_InvalidLiteral")
            throw new Exception(formatted);
    }
}
