"""Maintenance tests run against temporary files and simulated radio controls."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch,Mock
import wspr_admin as a
import wspr_update as u

class Maintenance(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name).resolve()
        self.old={k:k.encode() for k in a.FILES}
        self.old[a.INVENTORY]=a.inventory(self.old,u.VERSION)
        for k,v in self.old.items():
            p=self.root/k
            p.parent.mkdir(parents=True,exist_ok=True)
            a.write(p,v)
        self.keep=[self.root/k for k in ('opt/k4-fn-row/apps.d/10-ft8.app',
                   'var/local/k4-wspr/station','var/local/k4-world/world.sqlite')]
        for p in self.keep:
            p.parent.mkdir(parents=True,exist_ok=True)
            p.write_bytes(b'private')
        for name in ('receiving','control','healthy','poll','lcd'):
            mock=patch.object(a,name)
            setattr(self,name,mock.start())
            self.addCleanup(mock.stop)
        self.poll.return_value=dict(monitoring=False,tx=False,tx_locked=False,armed=False,calibration={'running':False})

    def test_uninstall(self):
        self.assertEqual(a.installed(self.root),self.old)
        self.assertTrue(a.review(self.old,True)[0]['ticket'])
        refresh=Mock()
        a.apply(self.root,self.old,{},refresh)
        refresh.assert_called_once()
        self.assertFalse(any((self.root/k).exists() for k in self.old))
        self.assertTrue(all(p.read_bytes()==b'private' for p in self.keep))

    def test_upgrade_and_rollback(self):
        new=dict(self.old)
        new[a.PLUGINS[0]]=b'new'
        self.healthy.side_effect=RuntimeError()
        with self.assertRaises(RuntimeError):a.apply(self.root,self.old,new,Mock())
        self.assertEqual(a.installed(self.root),self.old)
        self.healthy.side_effect=None
        a.apply(self.root,self.old,new,Mock())
        self.assertEqual((self.root/a.PLUGINS[0]).read_bytes(),b'new')
        with self.assertRaises(RuntimeError):a.installed(self.root)
        self.assertTrue(all(p.read_bytes()==b'private' for p in self.keep))

    def test_inhibits(self):
        for field in ('monitoring','tx','tx_locked','armed'):
            with patch.dict(self.poll.return_value,{field:True}):
                with self.assertRaises(RuntimeError):a.apply(self.root,self.old,{},Mock())
        self.poll.return_value['calibration']['running']=True
        with self.assertRaises(RuntimeError):a.apply(self.root,self.old,{},Mock())
        self.control.assert_not_called()

    def test_wrong_ticket(self):
        with patch.object(a,'installed',return_value=self.old):
            with self.assertRaisesRegex(RuntimeError,'changed'):a.main(['remove','1','invalid'])
        self.control.assert_not_called()

    def test_unsigned(self):
        with self.assertRaises(RuntimeError):u.verify(bytes(4096))

    def test_signed(self):
        path=Path(__file__).parent/'build'/a.ARCHIVE
        if not path.exists():self.skipTest('Run package.py --sign first')
        data=path.read_bytes()
        version,files=u.verify(data,current='v0.0.0')
        self.assertEqual(version,u.VERSION)
        with self.assertRaisesRegex(RuntimeError,'already installed'):u.verify(data)
        with self.assertRaisesRegex(RuntimeError,'older'):u.verify(data,current='v999.0.0')
        with self.assertRaisesRegex(RuntimeError,'damaged'):u.verify(b'!' + data[1:])
        with patch.object(a,'read_drive',return_value=('drive-a',data)) as read,patch.object(u,'verify',return_value=(version,dict(files))) as verify:
            result,new=a.review(self.old,False)
            self.assertEqual(new,files)
            read.return_value=('drive-b',data)
            verify.return_value=(version,dict(files))
            self.assertNotEqual(result['ticket'],a.review(self.old,False)[0]['ticket'])
            a.apply(self.root,self.old,new,Mock())
            self.assertEqual(a.installed(self.root),files)
