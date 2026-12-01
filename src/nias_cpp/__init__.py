# This file is part of the NiAS project (https://github.com/nias-project).
# Copyright NiAS developers and contributors. All rights reserved.
# License: BSD 2-Clause License (https://opensource.org/licenses/BSD-2-Clause)

from pathlib import Path

# import python bindings for C++ code
from .nias_cpp_bindings import *  # noqa F403

__version__ = "0.1.7"


def include_dir() -> str:
    "Return the path to the nias_cpp include directory"
    return Path(__file__).parent.resolve() / "src"


def cmake_dir() -> str:
    "Return the path to the nias_cpp CMake package directory."
    return Path(__file__).parent.resolve()


__all__ = (
    "__version__",
    "cmake_dir",
    "include_dir",
)
