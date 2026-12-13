// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

// NAOT-LLVM: the compiler can leave the hash codes of generic instantiations, arrays, pointers and byrefs out of
// their MethodTables (--omitcompositetypehashcodes), and the runtime then computes them from the components. A type
// made at runtime has to find the one the compiler made, which the type loader looks up by that hash code.
unsafe static class TestCompositeTypeHashCodes
{
    class Atom;
    struct Pair<TFirst, TSecond>;

    public static void Run()
    {
        Console.WriteLine(nameof(TestCompositeTypeHashCodes));

        Check(typeof(List<int>), typeof(List<>).MakeGenericType(Get(typeof(int))));
        Check(typeof(Dictionary<string, Atom>), typeof(Dictionary<,>).MakeGenericType(Get(typeof(string)), Get(typeof(Atom))));
        Check(typeof(Pair<Atom, Pair<int, Atom>>), typeof(Pair<,>).MakeGenericType(Get(typeof(Atom)), typeof(Pair<,>).MakeGenericType(Get(typeof(int)), Get(typeof(Atom)))));
        Check(typeof(List<KeyValuePair<int, Atom[]>>), typeof(List<>).MakeGenericType(typeof(KeyValuePair<,>).MakeGenericType(Get(typeof(int)), Get(typeof(Atom)).MakeArrayType())));

        Check(typeof(Atom[]), Get(typeof(Atom)).MakeArrayType());
        Check(typeof(int[,]), Get(typeof(int)).MakeArrayType(2));
        Check(typeof(List<int>[]), Get(typeof(List<int>)).MakeArrayType());
        Check(typeof(Pair<int, Atom>[][]), Get(typeof(Pair<int, Atom>[])).MakeArrayType());
        Check(typeof(int*), Get(typeof(int)).MakePointerType());
        Check(typeof(Pair<int, int>*[]), Get(typeof(Pair<int, int>)).MakePointerType().MakeArrayType());

        // The hash code is the same however the type was reached.
        if (typeof(Dictionary<string, Atom>).TypeHandle.GetHashCode() != typeof(Dictionary<,>).MakeGenericType(Get(typeof(string)), Get(typeof(Atom))).TypeHandle.GetHashCode())
            throw new Exception("RuntimeTypeHandle.GetHashCode");
        if (typeof(int[]).TypeHandle.GetHashCode() == 0 || typeof(List<string>).TypeHandle.GetHashCode() == 0)
            throw new Exception("RuntimeTypeHandle.GetHashCode is zero");
    }

    static void Check(Type expected, Type actual)
    {
        if (expected != actual)
            throw new Exception($"{actual} is not the compiled {expected}");
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static Type Get(Type t) => t;
}
