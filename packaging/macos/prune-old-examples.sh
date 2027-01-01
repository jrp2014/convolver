#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# The tools preinstall runs before Installer replaces artifact-manifest.json.
# Cleanup is optional. If the manifest or a system tool is unavailable, keep
# the files and let Installer continue.
/usr/bin/perl - "${2:-}" <<'PERL' || exit 0
use strict;
use warnings;
use JSON::PP;
use Digest::SHA;
use Fcntl qw(O_RDONLY O_NOFOLLOW O_NONBLOCK);

my ($support) = @ARGV;
my ($library) = $support =~ m{\A(/(?:.*/)?Library)/Application Support/Convolver\z};
exit 0 unless defined $library;
for my $dir ($library, 'Application Support', 'Convolver') {
    exit 0 if -l $dir || !chdir $dir;
}
exit 0 unless -d 'presets' && !-l 'presets';
my $manifest = 'artifact-manifest.json';
sysopen(my $record, $manifest, O_RDONLY | O_NOFOLLOW | O_NONBLOCK) or exit 0;
exit 0 unless -f $record;
my $data = eval { local $/; decode_json(<$record>) };
exit 0 unless ref($data) eq 'HASH' && ref($data->{files}) eq 'HASH';

# Only the 18 published example directories and their known names are in
# scope. Never use a path supplied by the manifest as a filesystem path.
my $removed = 0;
sub unchanged {
    my ($name, $key) = @_;
    my $wanted = $data->{files}{"presets/$key"};
    return unless defined($wanted) && !ref($wanted) && $wanted =~ /\A[0-9a-f]{64}\z/;
    sysopen(my $file, $name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK) or return;
    return unless -f $file;
    my $hash = eval { Digest::SHA->new(256)->addfile($file)->hexdigest };
    return defined($hash) && $hash eq $wanted;
}

chdir 'presets' or exit 0;
for my $name (qw(README.md examples.json)) {
    ++$removed if unchanged($name, $name) && unlink $name;
}
for my $dir (glob('{identity,echo,repeat}-{44100,48000,96000}-{mono,stereo}')) {
    next if -l $dir || !chdir $dir;
    # An edited or additional filter may use the impulse beside it.
    # Read the whole directory before removing any member of the example.
    if (opendir(my $entries, '.')) {
        my @files = grep { $_ ne '.' && $_ ne '..' } readdir $entries;
        closedir $entries;
        my %allowed = map { $_ => 1 } ('filter.cfg', 'impulse.wav', "$dir.vstpreset");
        # Finder metadata can stay without protecting the example files.
        @files = grep { $_ ne '.DS_Store' } @files if -f '.DS_Store' && !-l '.DS_Store';
        unless (grep { !$allowed{$_} || !unchanged($_, "$dir/$_") } @files) {
            $removed += unlink @files if @files;
        }
    }
    chdir '..' or exit 0;
    rmdir $dir if grep { exists $data->{files}{"presets/$dir/$_"} } ('impulse.wav', 'filter.cfg', "$dir.vstpreset");
}
if ($removed) {
    chdir '..' or exit 0;
    rmdir 'presets';  # Only if empty.
    # Write the line at once, then stay for a moment: macOS can lose what a
    # script writes just before it ends (REL-69).
    $| = 1;
    print "Convolver: removed $removed unchanged example files from $support/presets\n";
    sleep 1;
}
PERL
