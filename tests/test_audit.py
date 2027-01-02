"""The commits docs/audit.tsv cites (tools/quality/audit.py), against a scratch repository."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'/'quality'))
import audit


class CitedCommits(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory();self.addCleanup(tmp.cleanup);self.root=Path(tmp.name)
        patch=mock.patch.object(audit,'ROOT',self.root);patch.start();self.addCleanup(patch.stop)
        (self.root/'src').mkdir();self.git('init','-q')
        self.both=self.commit({'Ball.c':'int ball;\n','Wind.c':'int wind;\n'})
        self.ball=self.commit({'Ball.c':'int ball;\nint spin;\n'})

    def git(self,*args):
        return subprocess.run(['git','-c','user.name=t','-c','user.email=t@example.com','-c','commit.gpgsign=false',*args],
                              cwd=self.root,stdout=subprocess.PIPE,check=True,encoding='utf-8').stdout.strip()

    def commit(self,files):
        for name,text in files.items():(self.root/'src'/name).write_text(text)
        self.git('add','-A');self.git('commit','-q','-m','change');return self.git('rev-parse','--short=8','HEAD')

    def check(self,file,commit):
        return audit.check_commits({file:('done',commit,'reviewer')})

    def test_commit_that_touches_the_file_passes(self):
        self.assertEqual(self.check('Ball.c',self.ball),[])
        self.assertEqual(self.check('Wind.c',self.both),[])

    def test_commit_that_misses_the_file_fails(self):
        self.assertEqual(len(self.check('Wind.c',self.ball)),1)

    def test_unknown_commit_fails(self):
        self.assertEqual(len(self.check('Ball.c','deadbeef')),1)

    def test_open_row_is_not_checked(self):
        self.assertEqual(audit.check_commits({'Ball.c':('open','','')}),[])

    def test_later_rename_passes(self):
        self.git('mv','src/Ball.c','src/GolfBall.c');self.git('commit','-q','-m','rename')
        self.assertEqual(self.check('GolfBall.c',self.ball),[])

    def test_shallow_clone_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(['git','clone','-q','--depth','1','file://%s'%self.root,tmp],check=True)
            with mock.patch.object(audit,'ROOT',Path(tmp)):self.assertIn('shallow',self.check('Ball.c',self.ball)[0])


if __name__=='__main__':unittest.main()
