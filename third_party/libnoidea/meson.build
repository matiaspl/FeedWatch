project('libnoidea', 'c',
  version: '0.1.0',
  default_options: ['c_std=c99',
                      'warning_level=3',
                      'buildtype=release',
                      'b_ndebug=if-release'],
  meson_version: '>= 0.47.0')

cc = meson.get_compiler('c')

# API/ABI version (soversion) for the library
noidea_soname_version       = '0.1.0'

add_project_arguments('-D_POSIX_C_SOURCE=200809L', language : 'c')

add_project_arguments(cc.get_supported_arguments([
    '-Wsign-compare',
    '-Wundef',
    '-Wpointer-arith',
    '-Wvolatile-register-var',
    '-Wformat',
    '-Wformat-security',
    '-Wduplicated-branches',
    '-Wduplicated-cond',
    '-Wbad-function-cast',
    '-Wwrite-strings',
    '-Wmissing-prototypes',
    '-Werror-implicit-function-declaration',
    '-Winit-self',
    '-Wlogical-op',
    '-Wshadow=local',
    '-Wmultistatement-macros',
    '-pipe'
]), language: ['c'])

if get_option('extra_checks')
    add_project_arguments(cc.get_supported_arguments([
        '-Werror=missing-field-initializers',
        '-Werror=format',
        '-Werror=return-mismatch',
        '-Werror=incompatible-pointer-types',
        '-Werror=restrict',
        '-Werror=int-conversion',
        '-Werror=implicit-int',
        '-Werror=declaration-missing-parameter-type',
        '-Werror=excess-initializers',
    ]), language: ['c'])
endif

#
# The libnoidea Library
#

noidea_core_sources = files(
  'src/recv.c',
  'src/scramble.c',
)
noidea_core_deps = []
noidea_core_cargs = []
noidea_core_export_cflags = []

noidea_example_sources = files(
  'examples/ndi.c',
)
noidea_example_deps = []
noidea_example_cargs = []


if host_machine.system() == 'windows'
    winsock2 = cc.find_library('ws2_32', required: true)
    noidea_core_deps += [winsock2]
    noidea_example_deps += [winsock2]
endif

conf_export = configuration_data()

if get_option('default_library') == 'static'
  noidea_core_export_cflags += '-DNOIDEA_STATIC'
elif get_option('default_library') == 'both'
  error('shared+static compilation mode not supported')
endif

noidea_example_cargs += noidea_core_export_cflags

if host_machine.system() == 'windows'
  noidea_core_cargs += '-DNOIDEA_EXPORT'
endif

poll_src = '''
#include <stddef.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
# if _WIN32_WINNT < 0x600
#  error Needs vista+
# endif
# if defined(_MSC_VER)
#   error
# endif
#else
#include <poll.h>
#endif
int main() {
  poll(NULL, 0, 0);
}
'''

if cc.links(poll_src)
    add_project_arguments('-DHAVE_POLL=1', language: 'c')
else
    noidea_core_sources += 'compat/poll.c'
    noidea_example_sources += 'compat/poll.c'
endif

libnoidea = library('noidea',
    noidea_core_sources,
    include_directories: include_directories('include'),
    c_args: [noidea_core_cargs, noidea_core_export_cflags],
    version: noidea_soname_version,
    dependencies: noidea_core_deps,
    install: true)

install_headers(
    'include/noidea/noidea.h',
    'include/noidea/packet.h',
    'include/noidea/recv.h',
    subdir: 'noidea'
)

pkg = import('pkgconfig')
pkg.generate(
  name: meson.project_name(),
  description: 'Open-source library to interact with NDI® streams.',
  libraries: libnoidea,
  version: meson.project_version(),
  extra_cflags: noidea_core_export_cflags,
)


#
# Example Executable
#

# mDNS discovery specifics

microdns_dep = dependency('microdns', required: get_option('microdns'))
if microdns_dep.found()
  threads_dep = dependency('threads', required: false)
  noidea_example_cargs += '-DNOIDEA_EXT_DISCOVERY'
  noidea_example_sources += files('extensions/discovery.c')
  noidea_example_deps += [threads_dep, microdns_dep]
endif

executable('ndi',
           noidea_example_sources,
           c_args: noidea_example_cargs,
           include_directories: include_directories('include'),
           install: true,
           link_with: [libnoidea],
           dependencies: noidea_example_deps)
