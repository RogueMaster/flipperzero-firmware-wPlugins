import unittest

from tools.check_test_vectors import code_without_comments


class VectorReferenceTests(unittest.TestCase):
    def test_comment_cannot_claim_vector(self):
        source = (
            '// "lib/host_tests/vectors/fake.hfvec"\n'
            '/* "lib/host_tests/vectors/also_fake.samvec" */\n'
            'open("lib/host_tests/vectors/real.uhfvec");\n'
        )
        code = code_without_comments(source)
        self.assertNotIn("fake.hfvec", code)
        self.assertNotIn("also_fake.samvec", code)
        self.assertIn("real.uhfvec", code)

    def test_comment_marker_inside_string_is_preserved(self):
        code = code_without_comments('const char* text = "https://example.com/a/*b";')
        self.assertIn("https://example.com/a/*b", code)


if __name__ == "__main__":
    unittest.main()
